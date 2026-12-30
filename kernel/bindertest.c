// The first program in QEMU: mounts binderfs and lets two processes talk through Binder.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <linux/android/binder.h>

struct __attribute__((packed)) out { uint32_t c1; binder_uintptr_t free; uint32_t c2; struct binder_transaction_data t; };

static int fail(const char *what) { printf("BINDER FAIL: %s: %s\n", what, strerror(errno)); fflush(stdout); return 1; }

static int start(const char *path)
{
    struct binder_version v = { 0 };
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0 || ioctl(fd, BINDER_VERSION, &v) || mmap(0, 1 << 20, PROT_READ, MAP_PRIVATE, fd, 0) == MAP_FAILED)
        return -1;
    if (v.protocol_version != BINDER_CURRENT_PROTOCOL_VERSION) {
        printf("protocol %d\n", v.protocol_version);
        return -1;
    }
    return fd;
}

// Sends what is in w, then reads until the wanted answer comes
static int talk(int fd, void *w, size_t n, uint32_t want, struct binder_transaction_data *got)
{
    char r[512];
    for (;;) {
        struct binder_write_read b = { .write_size = n, .write_buffer = (uintptr_t)w, .read_size = sizeof r, .read_buffer = (uintptr_t)r };
        if (ioctl(fd, BINDER_WRITE_READ, &b) < 0)
            return -1;
        n = 0;
        for (char *p = r, *end = r + b.read_consumed; p < end;) {
            uint32_t c;
            memcpy(&c, p, 4);
            p += 4;
            if (c == want) {
                memcpy(got, p, sizeof *got);
                return 0;
            }
            if (c == BR_DEAD_REPLY || c == BR_FAILED_REPLY)
                return -1;
            p += _IOC_SIZE(c);
        }
    }
}

static int server(const char *path, int ready)
{
    int fd = start(path), zero = 0;
    uint32_t enter = BC_ENTER_LOOPER;
    struct binder_transaction_data t;
    if (fd < 0 || ioctl(fd, BINDER_SET_CONTEXT_MGR, &zero) || write(ready, "x", 1) != 1)
        return fail("server");
    if (talk(fd, &enter, sizeof enter, BR_TRANSACTION, &t))
        return fail("waiting for a call");
    uint32_t number = *(uint32_t *)(uintptr_t)t.data.ptr.buffer * 2;
    struct out o = { .c1 = BC_FREE_BUFFER, .free = t.data.ptr.buffer, .c2 = BC_REPLY };
    o.t.data_size = 4;
    o.t.data.ptr.buffer = (uintptr_t)&number;
    struct binder_write_read b = { .write_size = sizeof o, .write_buffer = (uintptr_t)&o };
    if (ioctl(fd, BINDER_WRITE_READ, &b) < 0)
        return fail("answering");
    sleep(1);
    return 0;
}

static int try(const char *path)
{
    int p[2];
    char c;
    if (pipe(p))
        return fail("pipe");
    pid_t child = fork();
    if (!child) {
        close(p[0]);
        _exit(server(path, p[1]));
    }
    close(p[1]);
    if (read(p[0], &c, 1) != 1)
        return fail("the server did not start");
    int fd = start(path);
    uint32_t number = 21;
    struct __attribute__((packed)) { uint32_t c; struct binder_transaction_data t; } o = { .c = BC_TRANSACTION };
    struct binder_transaction_data t;
    o.t.code = 1;
    o.t.data_size = 4;
    o.t.data.ptr.buffer = (uintptr_t)&number;
    if (fd < 0 || talk(fd, &o, sizeof o, BR_REPLY, &t))
        return fail("calling");
    number = *(uint32_t *)(uintptr_t)t.data.ptr.buffer;
    waitpid(child, 0, 0);
    printf("%s: 21 went in, %u came back\n", path, number);
    return number != 42;
}

int main(void)
{
    int bad = 0;
    int first = getpid() == 1;                  // or a normal program on a system that runs
    if (!first)
        goto test;
    mkdir("/dev", 0755);
    mkdir("/proc", 0755);
    mkdir("/sys", 0755);
    mount("dev", "/dev", "devtmpfs", 0, 0);
    mount("proc", "/proc", "proc", 0, 0);
    mount("sys", "/sys", "sysfs", 0, 0);
    int con = open("/dev/console", O_RDWR);
    for (int i = 0; i < 3; i++)
        dup2(con, i);
test:
    mkdir("/dev/binderfs", 0755);
    if (mount("binder", "/dev/binderfs", "binder", 0, 0))
        bad = fail("mounting binderfs");
    else
        bad = try("/dev/binderfs/binder") | try("/dev/binderfs/hwbinder") | try("/dev/binderfs/vndbinder");
    static const char *const v1[] = { "cpu", "cpuset", "memory", "blkio" };
    for (int i = 0; i < 4; i++) {
        char d[32];
        snprintf(d, sizeof d, "/dev/cg-%s", v1[i]);
        mkdir(d, 0755);
        if (mount("none", d, "cgroup", 0, v1[i]))
            bad |= fail(v1[i]);
    }
    int m = memfd_create("x", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (m < 0 || fcntl(m, F_ADD_SEALS, F_SEAL_FUTURE_WRITE))
        bad |= fail("memfd");
    if (access("/sys/fs/selinux", F_OK))
        bad |= fail("SELinux");
    printf(bad ? "ANDROID KERNEL TEST: FAILED\n" : "ANDROID KERNEL TEST: ALL GOOD\n");
    fflush(stdout);
    if (!first)
        return bad;
    sync();
    reboot(RB_POWER_OFF);
    for (;;)
        pause();
}
