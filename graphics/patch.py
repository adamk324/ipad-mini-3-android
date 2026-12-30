#!/usr/bin/env python3
"""Our small changes to Mesa, for Android on the iPad. Usage: patch.py MESA"""
import pathlib, sys

top = pathlib.Path(sys.argv[1])


def change(path, old, new):
    f = top / path
    s = f.read_text(encoding="utf8")
    assert s.count(old) >= 1, (path, old)
    f.write_text(s.replace(old, new), encoding="utf8")


# Zink talks to the PowerVR driver directly. Android's own Vulkan loader would want it as an
# Android HAL, which this driver is not yet.
change("src/gallium/drivers/zink/zink_screen.c", '#define VK_LIBNAME "libvulkan.so"\n', '#define VK_LIBNAME "libvulkan_powervr_mesa.so"\n')
Z = "src/gallium/drivers/zink/zink_screen.c"
change(Z, 'util_dl_get_proc_address(screen->loader_lib, "vkGetInstanceProcAddr");\n', 'util_dl_get_proc_address(screen->loader_lib, "vk_icdGetInstanceProcAddr");\n')
change(Z, '   screen->vk_GetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)util_dl_get_proc_address(screen->loader_lib, "vkGetDeviceProcAddr");\n', "")
change(Z, "   if (!screen->vk_GetInstanceProcAddr ||\n       !screen->vk_GetDeviceProcAddr) {\n", "   if (!screen->vk_GetInstanceProcAddr) {\n")
change(Z, "   screen->instance = instance;\n", "   screen->instance = instance;\n"
       '   screen->vk_GetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)screen->vk_GetInstanceProcAddr(instance, "vkGetDeviceProcAddr");\n')

# Written for Linux, where Android differs
change("src/util/u_thread.c", "#if DETECT_OS_LINUX && !defined(__GLIBC__)\n", "#if DETECT_OS_LINUX && !defined(__GLIBC__) && !DETECT_OS_ANDROID\n")
change("src/imagination/vulkan/winsys/powervr/pvr_drm_bo.c", "#if __has_include(<execinfo.h>)\n", "#if __has_include(<execinfo.h>) && !defined(__ANDROID__)\n")
change("src/imagination/vulkan/pvr_arch_g9p_gfx.c", "nir_metadata_control_flow, &zero);", "nir_metadata_control_flow, (void *)&zero);")
change("src/imagination/g5p/g5p_texel_backend.h", "nir_get_tex_deref(t, ", "nir_get_tex_deref((nir_tex_instr *)t, ")

# The PowerVR driver only shows Android's own entrance there; Zink uses the usual one
change("src/vulkan/vulkan-android.sym", "\t\tHMI;\n", "\t\tHMI;\n\t\tvk_icdGetInstanceProcAddr;\n")
