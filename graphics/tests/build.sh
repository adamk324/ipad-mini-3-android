#!/bin/bash
# build.sh: needs zig, and in lib/ the iPad's own libc, libnativewindow, libEGL and libGLESv2 (adb pull)
export MSYS_NO_PATHCONV=1      # Git Bash on Windows would change the path of the linker
cd "$(dirname "$0")"; zig cc -target aarch64-linux-android -mcpu=baseline -nostdlib -ffreestanding -fno-stack-protector -O1 -fPIE -pie -w -Wl,--dynamic-linker=/system/bin/linker64 -Wl,--allow-shlib-undefined yuvtest.c lib/libc.so lib/libnativewindow.so lib/libEGL.so lib/libGLESv2.so -o yuvtest
