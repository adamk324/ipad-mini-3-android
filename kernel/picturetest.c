// Shows a picture the way Android will: a dumb buffer in ARGB8888 on the first display. Red,
// green, blue and white bars, a white frame at the edge, and a dot wherever a finger is.
// picturetest [SECONDS]. Afterwards the console comes back.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_mode.h>
#include <linux/input.h>

static int fail(const char *w) { printf("PICTURE FAIL: %s: %s\n", w, strerror(errno)); return 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

int main(int n, char **v)
{
    int seconds = n > 1 ? atoi(v[1]) : 30, fd = -1;
    uint32_t crtc[8], conn[8], enc[8];
    struct drm_mode_card_res r;
    for (int i = 0; i < 4; i++) {
        char p[32];
        snprintf(p, sizeof p, "/dev/dri/card%d", i);
        fd = open(p, O_RDWR | O_CLOEXEC);
        memset(&r, 0, sizeof r);
        if (fd >= 0 && !ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r) && r.count_crtcs && r.count_connectors) {
            char name[32] = "";
            struct drm_version ver = { .name = name, .name_len = sizeof name - 1 };
            ioctl(fd, DRM_IOCTL_VERSION, &ver);
            printf("display: %s, driver %s\n", p, name);
            break;
        }
        if (fd >= 0)
            close(fd);
        fd = -1;
    }
    if (fd < 0)
        return fail("no display");
    if (r.count_crtcs > 8 || r.count_connectors > 8 || r.count_encoders > 8)
        return fail("too many");
    r.count_fbs = 0;
    r.crtc_id_ptr = (uintptr_t)crtc; r.connector_id_ptr = (uintptr_t)conn; r.encoder_id_ptr = (uintptr_t)enc;
    if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r))
        return fail("resources");
    struct drm_mode_modeinfo m[32];
    struct drm_mode_get_connector c = { .connector_id = conn[0], .count_modes = 32, .modes_ptr = (uintptr_t)m };
    if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) || !c.count_modes)
        return fail("connector");
    uint32_t w = m[0].hdisplay, h = m[0].vdisplay;
    printf("mode: %u x %u at %u Hz\n", w, h, m[0].vrefresh);
    struct drm_mode_create_dumb d = { .width = w, .height = h, .bpp = 32 };
    if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &d))
        return fail("memory");
    struct drm_mode_fb_cmd2 f = { .width = w, .height = h, .pixel_format = DRM_FORMAT_ARGB8888, .handles = { d.handle }, .pitches = { d.pitch } };
    if (ioctl(fd, DRM_IOCTL_MODE_ADDFB2, &f))
        return fail("ARGB8888 is refused");
    struct drm_mode_map_dumb md = { .handle = d.handle };
    if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md))
        return fail("map");
    uint32_t *px = mmap(0, d.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, md.offset), s = d.pitch / 4;
    if (px == MAP_FAILED)
        return fail("mmap");
    static const uint32_t bars[] = { 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff };
    double t = now();
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++)
            px[y * s + x] = x < 8 || y < 8 || x >= w - 8 || y >= h - 8 ? 0xffffffff : y < h / 4 ? bars[x * 4 / w] : 0xff202020;
    printf("one full picture by the processor: %.0f ms\n", (now() - t) * 1000);
    struct drm_mode_crtc cr = { .set_connectors_ptr = (uintptr_t)conn, .count_connectors = 1, .crtc_id = crtc[0], .fb_id = f.fb_id, .mode_valid = 1, .mode = m[0] };
    if (ioctl(fd, DRM_IOCTL_SET_MASTER, 0))
        printf("not the master: %s\n", strerror(errno));
    if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &cr))
        return fail("showing it");
    printf("PICTURE: it is on the screen, ARGB8888\n");
    fflush(stdout);

    int touch = -1, mx = 0, my = 0, dots = 0, most = 0;
    for (int i = 0; i < 16 && touch < 0; i++) {
        char p[32], name[64] = "";
        struct input_absinfo ax, ay;
        snprintf(p, sizeof p, "/dev/input/event%d", i);
        int e = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (e < 0)
            continue;
        if (!ioctl(e, EVIOCGABS(ABS_MT_POSITION_X), &ax) && !ioctl(e, EVIOCGABS(ABS_MT_POSITION_Y), &ay) && ax.maximum > 0) {
            ioctl(e, EVIOCGNAME(sizeof name - 1), name);
            touch = e; mx = ax.maximum; my = ay.maximum;
            printf("touch: %s, %d x %d\n", name, mx + 1, my + 1);
        } else
            close(e);
    }
    if (touch < 0)
        printf("touch: none found\n");
    fflush(stdout);
    int slot = 0, x[16], y[16], down[16] = { 0 };
    for (double end = now() + seconds; now() < end;) {
        struct pollfd pf = { touch, POLLIN, 0 };
        struct input_event e;
        if (touch < 0 || poll(&pf, 1, 200) <= 0) {
            if (touch < 0)
                usleep(200000);
            continue;
        }
        while (read(touch, &e, sizeof e) == sizeof e) {
            if (e.type == EV_ABS && e.code == ABS_MT_SLOT)
                slot = e.value & 15;
            else if (e.type == EV_ABS && e.code == ABS_MT_TRACKING_ID)
                down[slot] = e.value >= 0;
            else if (e.type == EV_ABS && e.code == ABS_MT_POSITION_X)
                x[slot] = e.value;
            else if (e.type == EV_ABS && e.code == ABS_MT_POSITION_Y)
                y[slot] = e.value;
            else if (e.type == EV_SYN && e.code == SYN_REPORT) {
                int fingers = 0;
                for (int i = 0; i < 16; i++) {
                    if (!down[i])
                        continue;
                    fingers++;
                    dots++;
                    int cx = (int64_t)x[i] * (w - 1) / mx, cy = (int64_t)y[i] * (h - 1) / my;
                    for (int j = -12; j <= 12; j++)
                        for (int k = -12; k <= 12; k++)
                            if (j * j + k * k <= 144 && cy + j >= 0 && cy + j < (int)h && cx + k >= 0 && cx + k < (int)w)
                                px[(cy + j) * s + cx + k] = 0xff000000 | (0x40c0ff >> (i % 3 * 4)) | 0x303030;
                }
                if (fingers > most)
                    most = fingers;
            }
        }
    }
    printf("TOUCH: %d dots, up to %d fingers at once\n", dots, most);
    return 0;
}
