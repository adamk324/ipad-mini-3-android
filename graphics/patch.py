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

# In software Mesa draws through the display driver. Whoever opens that first is its master, and
# the composer would be locked out; so give it back. And accept any display, not only QEMU's.
A = "src/egl/drivers/dri2/platform_android.c"
change(A, "      /* If a vendor is explicitly provided, we use only that.\n", "      if (node_type == DRM_NODE_PRIMARY)\n         drmDropMaster(dri2_dpy->fd_render_gpu);\n\n      /* If a vendor is explicitly provided, we use only that.\n")
change(A, """      if (strcmp(dri2_dpy->driver_name, "vgem") == 0 ||
          strcmp(dri2_dpy->driver_name, "virtio_gpu") == 0) {
""", """      uint64_t dumb = 0;
      if (!drmGetCap(dri2_dpy->fd_render_gpu, DRM_CAP_DUMB_BUFFER, &dumb) && dumb) {
""")

# OpenGL for the kernel driver "powervr" is Zink. Without it, software takes over by itself.
change("src/loader/loader.c", "      driver = loader_get_kernel_driver_name(fd);\n\n   return driver;\n", """      driver = loader_get_kernel_driver_name(fd);
   if (driver && !strcmp(driver, "powervr")) {
      free(driver);
      driver = strdup("zink");
   }

   return driver;
""")

# Pictures of a video decoder (YUV). Built with the NDK, Mesa cannot ask Android's mapper 4 for their layout and falls
# back to a gralloc 0 module that does not know the buffers of GloDroid's minigbm: no EGL image, and surfaceflinger
# aborts. So read the layout from minigbm's handle (cros_gralloc_handle, 35 numbers), found with graphics/tests/yuvtest.c.
G = "src/util/u_gralloc/u_gralloc_fallback.c"
change(G, "static int\nfallback_gralloc_get_buffer_info(", """/* minigbm's handle: 0 files (one per plane, then its notes), 5 strides, 9 offsets, 19 height, 20 fourcc,
 * 26 mark, 30 planes, 31 size of the notes */
static const int *
minigbm_yuv(const native_handle_t *h)
{
   const int *d = h->data;
   if (h->numFds + h->numInts != 35 || (uint32_t)d[26] != 0xabcddcba || d[30] < 2 || d[30] > 3 || h->numFds < d[30])
      return NULL;
   return d;
}

static int
fallback_gralloc_get_color_info(struct u_gralloc *gralloc,
                                struct u_gralloc_buffer_handle *hnd,
                                struct u_gralloc_buffer_color_info *out)
{
   const int *d = minigbm_yuv(hnd->handle);
   uint32_t dataspace = 0;

   *out = (struct u_gralloc_buffer_color_info){
      .yuv_color_space = __DRI_YUV_COLOR_SPACE_ITU_REC601,
      .sample_range = __DRI_YUV_NARROW_RANGE,
      .horizontal_siting = __DRI_YUV_CHROMA_SITING_0_5,
      .vertical_siting = __DRI_YUV_CHROMA_SITING_0_5,
   };
   if (!d)
      return 0;
   if (d[31] == 1088 && hnd->handle->numFds > d[30]) {
      /* the notes: a name of 1024 bytes, the blend mode, the dataspace */
      void *m = mmap(NULL, 1088, PROT_READ, MAP_SHARED, d[hnd->handle->numFds - 1], 0);
      if (m != MAP_FAILED) {
         memcpy(&dataspace, (char *)m + 1028, 4);
         munmap(m, 1088);
      }
   }
   switch (dataspace >> 16 & 63) {
   case 1:
      out->yuv_color_space = __DRI_YUV_COLOR_SPACE_ITU_REC709;
      break;
   case 6:
   case 7:
      out->yuv_color_space = __DRI_YUV_COLOR_SPACE_ITU_REC2020;
      break;
   case 0:                      /* not said: HD video is BT.709 */
      if (d[19] >= 720)
         out->yuv_color_space = __DRI_YUV_COLOR_SPACE_ITU_REC709;
      break;
   }
   if ((dataspace >> 27 & 7) == 1)
      out->sample_range = __DRI_YUV_FULL_RANGE;
   return 0;
}

static int
fallback_gralloc_get_buffer_info(""")
change(G, "   if (is_hal_format_yuv(hnd->hal_format)) {\n", """   const int *d = minigbm_yuv(hnd->handle);
   if (d) {
      /* '9997' is Android's own name for YV12 with its strides */
      out->drm_fourcc = d[20] == DRM_FORMAT_YVU420_ANDROID ? DRM_FORMAT_YVU420 : d[20];
      out->modifier = DRM_FORMAT_MOD_LINEAR;
      out->num_planes = d[30];
      for (int i = 0; i < d[30]; i++) {
         out->fds[i] = d[i];
         out->strides[i] = d[5 + i];
         out->offsets[i] = d[9 + i];
      }
      return 0;
   }

   if (is_hal_format_yuv(hnd->hal_format)) {
""")
change(G, "#include <hardware/gralloc.h>\n", "#include <hardware/gralloc.h>\n#include <string.h>\n#include <sys/mman.h>\n\n#ifndef DRM_FORMAT_YVU420_ANDROID\n#define DRM_FORMAT_YVU420_ANDROID fourcc_code('9', '9', '9', '7')\n#endif\n")
change(G, "   gr->base.ops.destroy = destroy;\n", "   gr->base.ops.get_buffer_color_info = fallback_gralloc_get_color_info;\n   gr->base.ops.destroy = destroy;\n")
