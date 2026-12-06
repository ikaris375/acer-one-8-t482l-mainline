/* Link for Android arm64 and run with LD_LIBRARY_PATH=/vendor/lib64. */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern char *dlerror(void);
extern long write(int, const void *, unsigned long);
extern void _exit(int) __attribute__((noreturn));

static void line(const char *message)
{
    unsigned long size = 0;
    if (message)
        while (message[size])
            size++;
    if (size)
        write(2, message, size);
    write(2, "\n", 1);
}

static void *symbol(void *library, const char *name)
{
    void *address = dlsym(library, name);
    if (!address) {
        line(name);
        line(dlerror());
        _exit(1);
    }
    return address;
}

static void check(int ok, const char *step, unsigned (*error)(void))
{
    if (!ok) {
        unsigned code = error();
        char hex[] = "EGL error 0x0000";
        const char digits[] = "0123456789abcdef";
        for (unsigned i = 0; i < 4; ++i)
            hex[15 - i] = digits[(code >> (i * 4)) & 15];
        line(step);
        line(hex);
        _exit(1);
    }
}

void run(void)
{
    void *egl = dlopen("/vendor/lib64/egl/libEGL_mtk.so", 2);
    if (!egl) {
        line(dlerror());
        _exit(1);
    }
    void *gles = dlopen("/vendor/lib64/egl/libGLESv2_mtk.so", 2);
    if (!gles) {
        line(dlerror());
        _exit(1);
    }

    void *(*display_for)(void *) = symbol(egl, "eglGetDisplay");
    unsigned (*initialize)(void *, int *, int *) = symbol(egl, "eglInitialize");
    unsigned (*error)(void) = symbol(egl, "eglGetError");
    unsigned (*choose)(void *, const int *, void **, int, int *) = symbol(egl, "eglChooseConfig");
    unsigned (*bind)(unsigned) = symbol(egl, "eglBindAPI");
    void *(*pbuffer)(void *, void *, const int *) = symbol(egl, "eglCreatePbufferSurface");
    void *(*context)(void *, void *, void *, const int *) = symbol(egl, "eglCreateContext");
    unsigned (*current)(void *, void *, void *, void *) = symbol(egl, "eglMakeCurrent");

    void *display = display_for(0);
    check(display != 0, "eglGetDisplay", error);
    check(initialize(display, 0, 0), "eglInitialize", error);
    const int config_attrs[] = {0x3033, 1, 0x3040, 4, 0x3038};
    const int surface_attrs[] = {0x3057, 16, 0x3056, 16, 0x3038};
    const int context_attrs[] = {0x3098, 2, 0x3038};
    int count = 0;
    void *config = 0;
    check(choose(display, config_attrs, &config, 1, &count) && count,
          "eglChooseConfig: ES2 pbuffer", error);
    check(bind(0x30a0), "eglBindAPI", error);
    void *surface = pbuffer(display, config, surface_attrs);
    check(surface != 0, "eglCreatePbufferSurface", error);
    void *ctx = context(display, config, 0, context_attrs);
    check(ctx != 0, "eglCreateContext", error);
    check(current(display, surface, surface, ctx), "eglMakeCurrent", error);

    const char *(*get_string)(unsigned) = symbol(gles, "glGetString");
    void (*clear_color)(float, float, float, float) = symbol(gles, "glClearColor");
    void (*clear)(unsigned) = symbol(gles, "glClear");
    void (*finish)(void) = symbol(gles, "glFinish");
    void (*read_pixels)(int, int, int, int, unsigned, unsigned, void *) =
        symbol(gles, "glReadPixels");
    unsigned (*get_error)(void) = symbol(gles, "glGetError");
    unsigned char pixel[4] = {0};
    line(get_string(0x1f00));
    line(get_string(0x1f01));
    clear_color(1, 0, 0, 1);
    clear(0x4000);
    finish();
    read_pixels(8, 8, 1, 1, 0x1908, 0x1401, pixel);
    if (get_error() || pixel[0] != 255 || pixel[1] || pixel[2]) {
        line("Unexpected GLES readback");
        _exit(1);
    }
    line("PowerVR GLES clear and readback passed");
#ifdef PVR_SHARED_BUFFER_TEST
    extern void test_shared_buffer(void *, void *, void *);
    test_shared_buffer(egl, gles, display);
#endif
    _exit(0);
}

__asm__(".text\n.global _start\n_start:\nbl run\n");
