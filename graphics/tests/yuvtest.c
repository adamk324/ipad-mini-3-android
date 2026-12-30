// yuvtest: does OpenGL on this Android take the pictures of a video decoder (YUV)? For every format and size it makes
// one, fills four colour fields, draws it and compares the colours. Built without the NDK, see build.sh.
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long u64; typedef long i64;
typedef struct { u32 w, h, layers, format; u64 usage; u32 stride, r0; u64 r1; } Desc;
typedef struct { u32 n; struct { u8 *p; u32 pixel, row; } a[4]; } Planes;
typedef struct { int version, fds, ints; int d[]; } Handle;
int printf(const char *, ...); int strcmp(const char *, const char *); void *memset(void *, int, u64); void exit(int); int atoi(const char *);
int AHardwareBuffer_allocate(const Desc *, void **); void AHardwareBuffer_release(void *); void AHardwareBuffer_describe(void *, Desc *);
int AHardwareBuffer_lockPlanes(void *, u64, int, void *, Planes *); int AHardwareBuffer_unlock(void *, int *); const Handle *AHardwareBuffer_getNativeHandle(void *);
void *eglGetDisplay(void *); u32 eglInitialize(void *, int *, int *); u32 eglChooseConfig(void *, const int *, void **, int, int *);
void *eglCreateContext(void *, void *, void *, const int *); void *eglCreatePbufferSurface(void *, void *, const int *); u32 eglMakeCurrent(void *, void *, void *, void *);
void *eglGetProcAddress(const char *); int eglGetError(void); const u8 *glGetString(u32); u32 glGetError(void);
u32 glCreateShader(u32); void glShaderSource(u32, int, const char **, const int *); void glCompileShader(u32); void glGetShaderiv(u32, u32, int *); void glGetShaderInfoLog(u32, int, int *, char *);
u32 glCreateProgram(void); void glAttachShader(u32, u32); void glLinkProgram(u32); void glUseProgram(u32); void glBindAttribLocation(u32, u32, const char *);
void glGenTextures(int, u32 *); void glBindTexture(u32, u32); void glTexParameteri(u32, u32, int); void glDeleteTextures(int, const u32 *); void glTexImage2D(u32, int, int, int, int, int, u32, u32, const void *);
void glGenFramebuffers(int, u32 *); void glBindFramebuffer(u32, u32); void glFramebufferTexture2D(u32, u32, u32, u32, int); u32 glCheckFramebufferStatus(u32);
void glViewport(int, int, int, int); void glVertexAttribPointer(u32, int, u32, u8, int, const void *); void glEnableVertexAttribArray(u32); void glDrawArrays(u32, int, int);
void glClearColor(float, float, float, float); void glClear(u32); void glReadPixels(int, int, int, int, u32, u32, void *);
#define OES 0x8D65
static u32 shader(u32 t, const char *s) { u32 x = glCreateShader(t); int ok; char l[500]; glShaderSource(x, 1, &s, 0); glCompileShader(x); glGetShaderiv(x, 0x8B81, &ok); if (!ok) { glGetShaderInfoLog(x, 500, 0, l); printf("shader: %s\n", l); exit(1); } return x; }
static int near(int a, int b) { return a - b < 14 && b - a < 14; }
int main(int argc, char **argv)
{
    static const int cfg[] = { 0x3033, 1, 0x3040, 4, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3038 }, ctx[] = { 0x3098, 2, 0x3038 }, pb[] = { 0x3057, 16, 0x3056, 16, 0x3038 };
    void *d = eglGetDisplay(0), *c = 0; int n = 0, bad = 0;
    if (!eglInitialize(d, 0, 0) || !eglChooseConfig(d, cfg, &c, 1, &n) || !n) { printf("no EGL %x\n", eglGetError()); return 1; }
    void *s = eglCreatePbufferSurface(d, c, pb), *x = eglCreateContext(d, c, 0, ctx);
    if (!eglMakeCurrent(d, s, s, x)) { printf("no context %x\n", eglGetError()); return 1; }
    printf("%s\n", glGetString(0x1F01));
    void *(*client)(void *) = eglGetProcAddress("eglGetNativeClientBufferANDROID"), *(*image)(void *, void *, u32, void *, const int *) = eglGetProcAddress("eglCreateImageKHR");
    u32 (*destroy)(void *, void *) = eglGetProcAddress("eglDestroyImageKHR"); void (*target)(u32, void *) = eglGetProcAddress("glEGLImageTargetTexture2DOES");
    u32 p = glCreateProgram(), fb, ft;
    glAttachShader(p, shader(0x8B31, "attribute vec2 a; varying vec2 v; void main(){ v = a * 0.5 + 0.5; gl_Position = vec4(a, 0.0, 1.0); }"));
    glAttachShader(p, shader(0x8B30, "#extension GL_OES_EGL_image_external : require\nprecision mediump float; varying vec2 v; uniform samplerExternalOES t; void main(){ gl_FragColor = texture2D(t, v); }"));
    glBindAttribLocation(p, 0, "a"); glLinkProgram(p); glUseProgram(p);
    glGenTextures(1, &ft); glBindTexture(0xDE1, ft); glTexImage2D(0xDE1, 0, 0x1908, 64, 64, 0, 0x1908, 0x1401, 0);
    glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb); glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, ft, 0);
    if (glCheckFramebufferStatus(0x8D40) != 0x8CD5) { printf("no framebuffer\n"); return 1; }
    static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 }; glVertexAttribPointer(0, 2, 0x1406, 0, 0, quad); glEnableVertexAttribArray(0); glViewport(0, 0, 64, 64);
    static const struct { u32 f; const char *n; } F[] = { { 0x32315659, "YV12" }, { 0x23, "flexible 420" }, { 0x11, "NV21" }, { 1, "RGBA (to compare)" } };
    static const int S[][2] = { { 640, 360 }, { 256, 144 }, { 426, 240 }, { 1280, 720 }, { 1920, 1080 }, { 360, 640 }, { 854, 480 }, { 202, 360 }, { 608, 1080 } };
    static const u8 CC[2][4][3] = { { { 81, 90, 240 }, { 145, 54, 34 }, { 41, 240, 110 }, { 126, 128, 128 } },     // red, green, blue, grey; BT.601 limited
        { { 63, 102, 240 }, { 173, 42, 26 }, { 32, 240, 118 }, { 126, 128, 128 } } };                          // the same in BT.709, for HD
    static const u8 W[4][3] = { { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 128, 128, 128 } };
    int again = argc > 1 ? atoi(argv[1]) : 1;
    for (int round = 0; round < again; round++) for (int f = 0; f < 4; f++) for (int k = 0; k < 9; k++) {
        int w = S[k][0], h = S[k][1]; const u8 (*C)[3] = CC[h >= 720]; Desc q = { w, h, 1, F[f].f, 0x133 }; void *b = 0; Planes a = { 0 };
        int e = AHardwareBuffer_allocate(&q, &b); if (e || !b) { printf("%s %dx%d: not allocated (%d)\n", F[f].n, w, h, e); bad += f < 2; continue; }
        const Handle *H = AHardwareBuffer_getNativeHandle(b);
        if (!round && k == 2) { printf("  handle: %d fds, %d ints:", H->fds, H->ints); for (int i = H->fds; i < H->fds + H->ints && i < 60; i++) printf(" %x", H->d[i]); printf("\n"); }
        e = AHardwareBuffer_lockPlanes(b, 0x33, -1, 0, &a); if (e) { printf("%s %dx%d: not lockable (%d)\n", F[f].n, w, h, e); bad++; AHardwareBuffer_release(b); continue; }
        if (!round && k == 2 && f < 3) printf("  planes: %u; rows %u %u %u; steps %u %u %u; chroma at %ld %ld\n", a.n, a.a[0].row, a.a[1].row, a.a[2].row, a.a[0].pixel, a.a[1].pixel, a.a[2].pixel, (i64)(a.a[1].p - a.a[0].p), (i64)(a.a[2].p - a.a[0].p));
        for (int y = 0; y < h; y++) for (int xx = 0; xx < w; xx++) {
            int z = (y >= h / 2) * 2 + (xx >= w / 2); u8 *t = a.a[0].p + y * (u64)a.a[0].row + xx * a.a[0].pixel;
            if (f == 3) { t[0] = W[z][0]; t[1] = W[z][1]; t[2] = W[z][2]; t[3] = 255; continue; }
            *t = C[z][0]; if (!(y & 1) && !(xx & 1)) for (int j = 1; j < 3; j++) a.a[j].p[y / 2 * (u64)a.a[j].row + xx / 2 * a.a[j].pixel] = C[z][j];
        }
        AHardwareBuffer_unlock(b, 0);
        static const int keep[] = { 0x30D2, 1, 0x3038 }; void *I = image(d, 0, 0x3140, client(b), keep);
        if (!I) { printf("%s %dx%d: NO EGL IMAGE (%x)\n", F[f].n, w, h, eglGetError()); bad++; AHardwareBuffer_release(b); continue; }
        u32 t; glGenTextures(1, &t); glBindTexture(OES, t); glTexParameteri(OES, 0x2801, 0x2601); glTexParameteri(OES, 0x2800, 0x2601); glTexParameteri(OES, 0x2802, 0x812F); glTexParameteri(OES, 0x2803, 0x812F);
        target(OES, I); u32 g = glGetError(); glClearColor(1, 0, 1, 1); glClear(0x4000); glDrawArrays(5, 0, 4); static u8 o[64 * 64 * 4]; memset(o, 7, sizeof o); glReadPixels(0, 0, 64, 64, 0x1908, 0x1401, o); g = g ? g : glGetError();
        int wrong = 0; for (int z = 0; z < 4; z++) { u8 *v = o + ((z >> 1 ? 48 : 16) * 64 + (z & 1 ? 48 : 16)) * 4; for (int j = 0; j < 3; j++) wrong += !near(v[j], W[z][j]); }
        if (wrong || g) { printf("%s %dx%d: WRONG, GL error %x, colours", F[f].n, w, h, g); for (int z = 0; z < 4; z++) { u8 *v = o + ((z >> 1 ? 48 : 16) * 64 + (z & 1 ? 48 : 16)) * 4; printf(" %d,%d,%d", v[0], v[1], v[2]); } printf("\n"); bad++; }
        else if (!round) printf("%s %dx%d: right\n", F[f].n, w, h);
        glDeleteTextures(1, &t); destroy(d, I); AHardwareBuffer_release(b);
    }
    printf(bad ? "YUV TEST: %d WRONG\n" : "YUV TEST: ALL RIGHT\n", bad); return bad != 0;
}
__attribute__((noreturn)) void __libc_init(void *, void *, int (*)(int, char **), void *);
static void *none[2] = { (void *)-1, 0 }; struct { void *a, *b, *c, *d; } S0 = { none, none, none, 0 };
__attribute__((noreturn, used)) void start2(void *sp) { __libc_init(sp, 0, main, &S0); }
__asm__(".globl _start\n_start: mov x29, #0\n mov x30, #0\n mov x0, sp\n and sp, x0, #-16\n b start2\n");
