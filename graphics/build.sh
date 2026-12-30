#!/bin/bash
# Builds Orchard's Mesa (in ./mesa) for Android 12L with the NDK: OpenGL ES in software and
# through Zink, and the Vulkan driver for the PowerVR GPU. Usage: build.sh arm64|arm
set -e
case "$1" in
  arm64) T=aarch64-linux-android F=aarch64 C=armv8 L=lib64 GALLIUM=softpipe,zink VULKAN=imagination;;
  # Orchard's driver for the A7 only supports 64-bit programs, so 32-bit ones draw in software
  arm) T=armv7a-linux-androideabi F=arm C=armv7a L=lib GALLIUM=softpipe VULKAN=;;
  *) exit 1;;
esac
B="$ANDROID_NDK_LATEST_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
# Mesa brings its own libdrm; some parts of the PowerVR driver do not get its folder by themselves
(cd mesa && meson subprojects download libdrm > /dev/null)
DRM=$(ls -d "$PWD"/mesa/subprojects/libdrm-*/ | head -n 1)
cat > cross-$1.ini <<X
[built-in options]
c_args = ['-I$DRM', '-I${DRM}include/drm']
cpp_args = ['-I$DRM', '-I${DRM}include/drm']
[binaries]
ar = '$B/llvm-ar'
c = '$B/${T}32-clang'
cpp = ['$B/${T}32-clang++', '-fno-exceptions', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '--start-no-unused-arguments', '-static-libstdc++', '--end-no-unused-arguments']
c_ld = 'lld'
cpp_ld = 'lld'
strip = '$B/llvm-strip'
pkg-config = '/bin/false'
[host_machine]
system = 'android'
cpu_family = '$F'
cpu = '$C'
endian = 'little'
X
# The PowerVR driver's own small shaders are made by tools that run here
if [ ! -x tools/bin/pco_clc ]; then
  LLVM_CONFIG=llvm-config-18 meson setup build-tools mesa --prefix="$PWD/tools" --buildtype=release -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers= \
    -Dllvm=enabled -Dmesa-clc=enabled -Dinstall-mesa-clc=true -Dtools=imagination -Dprecomp-compiler=enabled -Dinstall-precomp-compiler=true -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
    > tools.log 2>&1 && meson install -C build-tools >> tools.log 2>&1 || { tail -n 60 tools.log; exit 1; }
fi
export PATH="$PWD/tools/bin:$PATH"
meson setup build-$1 mesa --cross-file cross-$1.ini --prefix=/vendor --libdir=$L --buildtype=release -Db_ndebug=true \
  -Dplatforms=android -Dplatform-sdk-version=32 -Dandroid-stub=true -Dandroid-libbacktrace=disabled \
  -Dandroid-strict=false -Dallow-fallback-for=libdrm \
  -Dgallium-drivers=$GALLIUM -Dvulkan-drivers=$VULKAN -Dllvm=disabled -Dmesa-clc=system -Dprecomp-compiler=system \
  -Degl=enabled -Dgbm=enabled -Dgles1=enabled -Dgles2=enabled -Dopengl=true -Dglx=disabled -Dglvnd=disabled \
  -Degl-lib-suffix=_mesa -Dgles-lib-suffix=_mesa -Dzstd=disabled -Dxmlconfig=disabled -Dexpat=disabled \
  -Dgallium-va=disabled -Dgallium-rusticl=false -Dvideo-codecs= -Dtools= -Dbuild-tests=false || { tail -n 60 build-$1/meson-logs/meson-log.txt; exit 1; }
ninja -C build-$1 -k 0 > ninja-$1.log 2>&1 || { echo "ERRORS:"; grep -E "error: |undefined symbol" ninja-$1.log | sort | uniq -c | sort -rn | cut -c1-240 | head -n 60; grep -c '^FAILED' ninja-$1.log; exit 1; }
tail -n 2 ninja-$1.log
DESTDIR="$PWD/out-$1" meson install -C build-$1 --no-rebuild --strip > /dev/null
find out-$1 \( -type f -o -type l \) -printf '%p %l %s\n'
mkdir -p result
"$B/${T}32-clang++" -shared -fPIC -O2 -Wall -Werror -fno-exceptions -fno-rtti -static-libstdc++ -I"$DRM" -I"${DRM}include/drm" graphics/picture_memory.cpp \
  -Lout-$1/vendor/$L -ldrm -llog -Wl,-soname,libgbm_mesa_wrapper.so -Wl,--no-undefined -o out-$1/vendor/$L/libgbm_mesa_wrapper.so
[ -z "$VULKAN" ] || "$B/llvm-readelf" -W --dyn-syms out-$1/vendor/$L/libvulkan_powervr_mesa.so | grep -q " vk_icdGetInstanceProcAddr$" || { echo "the PowerVR driver has no entrance for Zink"; exit 1; }
tar -C out-$1/vendor -czf result/mesa-$1.tar.gz .
for f in $(find out-$1 -name '*.so' -type f); do echo "$f: $("$B/llvm-readelf" -d "$f" | grep -E 'NEEDED|SONAME' | sed 's/.*\[//;s/\]//' | tr '\n' ' ')"; done | tee result/needs-$1.txt
