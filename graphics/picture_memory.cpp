// Memory for pictures, in place of GloDroid's libgbm_mesa_wrapper.so (same functions, see its
// gbm_mesa_wrapper.h). GloDroid asks Mesa's GBM, which only works with GPUs that it knows.
// Here every picture is a plain "dumb buffer" of the display driver: the screen can show it,
// the GPU can draw into it, and the processor can map it. Always linear.
#include <errno.h>
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <android/log.h>
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define SAY(...) __android_log_print(ANDROID_LOG_ERROR, "picture-memory", __VA_ARGS__)

static int bytes(uint32_t format)
{
    switch (format) {
    case DRM_FORMAT_R8:
        return 1;
    case DRM_FORMAT_GR88:
    case DRM_FORMAT_ARGB1555:
    case DRM_FORMAT_RGB565:
        return 2;
    case DRM_FORMAT_XRGB8888:
    case DRM_FORMAT_ARGB8888:
    case DRM_FORMAT_XBGR8888:
    case DRM_FORMAT_ABGR8888:
    case DRM_FORMAT_XRGB2101010:
    case DRM_FORMAT_XBGR2101010:
    case DRM_FORMAT_ARGB2101010:
    case DRM_FORMAT_ABGR2101010:
        return 4;
    case DRM_FORMAT_XBGR16161616F:
    case DRM_FORMAT_ABGR16161616F:
        return 8;
    }
    return 0;
}

// Pictures of a video decoder: brightness, then the colours at half the width and height (4:2:0),
// together or one after the other. Bytes per pixel of the brightness, 0 for all other formats.
static int video(uint32_t format)
{
    switch (format) {
    case DRM_FORMAT_NV12:
    case DRM_FORMAT_NV21:
    case DRM_FORMAT_YVU420:
    case fourcc_code('9', '9', '9', '7'):       // Android's YV12
        return 1;
    case DRM_FORMAT_P010:
        return 2;
    }
    return 0;
}

// The first card with a screen. Whoever opens it first would be its master and keep the
// composer out, so that is given back at once.
static int display()
{
    static int fd = -1;
    for (int i = 0; fd < 0 && i < 8; i++) {
        char path[32];
        uint64_t dumb = 0;
        snprintf(path, sizeof path, "/dev/dri/card%d", i);
        int f = open(path, O_RDWR | O_CLOEXEC);
        if (f < 0)
            continue;
        drmDropMaster(f);
        drmModeRes *r = drmModeGetResources(f);
        if (r && r->count_crtcs && r->count_connectors && !drmGetCap(f, DRM_CAP_DUMB_BUFFER, &dumb) && dumb)
            fd = f;
        else
            close(f);
        if (r)
            drmModeFreeResources(r);
    }
    if (fd < 0)
        SAY("there is no display to take memory from");
    return fd;
}

struct picture { int fd; size_t size; };

int get_gbm_mesa_format(uint32_t drm_format) { return bytes(drm_format) || video(drm_format) ? (int)drm_format : 0; }
void *gbm_mesa_dev_create(int) { return calloc(1, 1); }
void gbm_mesa_dev_destroy(void *p) { free(p); }

int gbm_mesa_alloc(void *, int width, int height, uint32_t format, bool, bool, int *out_fd, int *out_stride, uint64_t *out_modifier)
{
    int fd = display(), size = bytes(format), row = 0;
    const int luma = video(format);
    if (luma)
        size = 1;
    struct drm_mode_create_dumb c = {};
    if (fd < 0 || !size || width <= 0 || height <= 0)
        return -EINVAL;
    c.width = width;
    c.height = height;
    c.bpp = size * 8;
    if (height == 1) {                          // no picture, just that many bytes
        c.width = 1024;
        c.height = ((uint64_t)width * size + 4095) / 4096;
        c.bpp = 32;
    }
    if (luma) {
        // The A7 reads rows of 16 texels at a time, in every plane. minigbm halves this row for the
        // colours of YV12, so 128 leaves them on 64 bytes, as the pictures that worked before.
        row = (width * luma + 127) & ~127;
        c.width = 1024;
        c.height = ((uint64_t)row * (height + (height + 1) / 2) + 4095) / 4096;
        c.bpp = 32;
    }
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &c)) {
        int e = errno;
        SAY("no memory for %d x %d: %d", width, height, e);
        return -e;
    }
    int bad = drmPrimeHandleToFD(fd, c.handle, DRM_CLOEXEC | DRM_RDWR, out_fd) ? -errno : 0;
    struct drm_mode_destroy_dumb d = { c.handle };
    drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);      // out_fd keeps the memory
    if (bad)
        SAY("%d x %d cannot be shared: %d", width, height, bad);
    *out_stride = luma ? row : height == 1 ? width * size : (int)c.pitch;
    *out_modifier = DRM_FORMAT_MOD_LINEAR;
    return bad;
}

void *gbm_import(void *, int buf_fd, int, int, int, int, uint32_t)
{
    off_t size = lseek(buf_fd, 0, SEEK_END);
    int fd = fcntl(buf_fd, F_DUPFD_CLOEXEC, 0);
    if (size <= 0 || fd < 0) {
        SAY("a picture without size: %d", errno);
        if (fd >= 0)
            close(fd);
        return nullptr;
    }
    auto *p = (struct picture *)malloc(sizeof(struct picture));
    p->fd = fd;
    p->size = size;
    return p;
}

void gbm_free(void *v)
{
    auto *p = (struct picture *)v;
    if (p) {
        close(p->fd);
        free(p);
    }
}

static void sync(struct picture *p, uint64_t flags)
{
    struct dma_buf_sync s = { flags | DMA_BUF_SYNC_RW };
    while (ioctl(p->fd, DMA_BUF_IOCTL_SYNC, &s) && (errno == EINTR || errno == EAGAIN))
        ;
}

void gbm_map(void *v, int, int, void **addr, void **map_data)
{
    auto *p = (struct picture *)v;
    *addr = p ? mmap(nullptr, p->size, PROT_READ | PROT_WRITE, MAP_SHARED, p->fd, 0) : MAP_FAILED;
    *map_data = *addr;
    if (*addr == MAP_FAILED)
        SAY("a picture cannot be mapped: %d", errno);
    else
        sync(p, DMA_BUF_SYNC_START);
}

void gbm_unmap(void *v, void *map_data)
{
    auto *p = (struct picture *)v;
    sync(p, DMA_BUF_SYNC_END);
    munmap(map_data, p->size);
}
