/* Check GPU import and CPU-visible rendering into a shared linear DMA-BUF. */
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <poll.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern long write(int, const void *, unsigned long);
extern void _exit(int) __attribute__((noreturn));

static void require(int passed, const char *message)
{
    if (!passed) {
        unsigned long length = 0;
        while (message[length])
            length++;
        write(2, message, length);
        write(2, "\n", 1);
        _exit(2);
    }
}

static void test_native_fence(void *(*get_proc)(const char *), void *display,
                              void (*flush)(void))
{
    enum {
        native_fence_sync = 0x3144,
        egl_none = 0x3038,
    };
    void *(*create_sync)(void *, unsigned, const int *) = get_proc("eglCreateSyncKHR");
    int (*fence_fd)(void *, void *) = get_proc("eglDupNativeFenceFDANDROID");
    unsigned (*destroy_sync)(void *, void *) = get_proc("eglDestroySyncKHR");
    require(create_sync && fence_fd && destroy_sync && flush, "Native fence functions unavailable");
    const int attributes[] = {egl_none};
    void *fence = create_sync(display, native_fence_sync, attributes);
    require(fence != 0, "eglCreateSyncKHR native fence failed");
    flush();
    struct pollfd completion = {.fd = fence_fd(display, fence), .events = POLLIN};
    require(completion.fd >= 0, "eglDupNativeFenceFDANDROID failed");
    require(poll(&completion, 1, 3000) == 1 && (completion.revents & POLLIN),
            "PowerVR native fence did not signal");
    close(completion.fd);
    destroy_sync(display, fence);
    static const char passed[] = "PowerVR native fence signaled\n";
    write(2, passed, sizeof(passed) - 1);
}

static void test_kms_buffer(int dma_buf, unsigned width, unsigned height,
                            unsigned fourcc, unsigned pitch)
{
    void *drm = dlopen("/vendor/lib64/libdrm.so", 2);
    require(drm != 0, "Loading libdrm failed");
    int (*import)(int, int, unsigned *) = dlsym(drm, "drmPrimeFDToHandle");
    int (*add_fb)(int, unsigned, unsigned, unsigned, const unsigned *,
                  const unsigned *, const unsigned *, unsigned *, unsigned) =
        dlsym(drm, "drmModeAddFB2");
    int (*remove_fb)(int, unsigned) = dlsym(drm, "drmModeRmFB");
    require(import && add_fb && remove_fb, "DRM PRIME/framebuffer functions unavailable");
    int card = open("/dev/dri/card1", O_RDWR | O_CLOEXEC);
    require(card >= 0, "Opening MediaTek card1 failed");
    unsigned handles[4] = {0}, pitches[4] = {pitch}, offsets[4] = {0}, fb;
    require(import(card, dma_buf, handles) == 0, "MediaTek DRM PRIME import failed");
    require(add_fb(card, width, height, fourcc, handles, pitches, offsets, &fb, 0) == 0,
            "MediaTek DRM framebuffer registration failed");
    require(remove_fb(card, fb) == 0, "MediaTek DRM framebuffer cleanup failed");
    close(card);
    static const char passed[] = "MediaTek DRM imported PowerVR DMA-BUF and registered a framebuffer\n";
    write(2, passed, sizeof(passed) - 1);
}

void test_shared_buffer(void *egl, void *gles, void *display)
{
    enum {
        width = 800, height = 1280, stride = width * 4,
        texture_2d = 0x0de1, framebuffer = 0x8d40,
        color_attachment = 0x8ce0, framebuffer_complete = 0x8cd5,
        color_buffer_bit = 0x4000, rgba = 0x1908, unsigned_byte = 0x1401,
        egl_none = 0x3038, egl_width = 0x3057, egl_height = 0x3056,
        egl_linux_dmabuf = 0x3270, egl_fourcc = 0x3271,
        egl_plane_fd = 0x3272, egl_plane_offset = 0x3273, egl_plane_pitch = 0x3274,
        abgr8888 = 'A' | ('B' << 8) | ('2' << 16) | ('4' << 24),
    };
    struct dma_heap_allocation_data request = {
        .len = height * stride, .fd_flags = O_RDWR | O_CLOEXEC,
    };
    int heap = open("/dev/dma_heap/system", O_RDWR | O_CLOEXEC);
    require(heap >= 0, "open system DMA heap failed");
    require(ioctl(heap, DMA_HEAP_IOCTL_ALLOC, &request) == 0, "DMA heap allocation failed");

    void *(*get_proc)(const char *) = dlsym(egl, "eglGetProcAddress");
    require(get_proc != 0, "eglGetProcAddress unavailable");
    void *(*create_image)(void *, void *, unsigned, void *, const int *) =
        get_proc("eglCreateImageKHR");
    void (*image_texture)(unsigned, void *) = get_proc("glEGLImageTargetTexture2DOES");
    require(create_image && image_texture, "DMA-BUF image functions unavailable");

    int attributes[] = {
        egl_width, width, egl_height, height, egl_fourcc, abgr8888,
        egl_plane_fd, request.fd, egl_plane_offset, 0, egl_plane_pitch, stride,
        egl_none,
    };
    void *image = create_image(display, 0, egl_linux_dmabuf, 0, attributes);
    require(image != 0, "eglCreateImageKHR DMA-BUF import failed");

    void (*gen_textures)(int, unsigned *) = dlsym(gles, "glGenTextures");
    void (*bind_texture)(unsigned, unsigned) = dlsym(gles, "glBindTexture");
    void (*gen_framebuffers)(int, unsigned *) = dlsym(gles, "glGenFramebuffers");
    void (*bind_framebuffer)(unsigned, unsigned) = dlsym(gles, "glBindFramebuffer");
    void (*attach_texture)(unsigned, unsigned, unsigned, unsigned, int) =
        dlsym(gles, "glFramebufferTexture2D");
    unsigned (*check_framebuffer)(unsigned) = dlsym(gles, "glCheckFramebufferStatus");
    void (*clear_color)(float, float, float, float) = dlsym(gles, "glClearColor");
    void (*clear)(unsigned) = dlsym(gles, "glClear");
    void (*finish)(void) = dlsym(gles, "glFinish");
    void (*read_pixels)(int, int, int, int, unsigned, unsigned, void *) =
        dlsym(gles, "glReadPixels");
    require(gen_textures && bind_texture && gen_framebuffers && bind_framebuffer &&
            attach_texture && check_framebuffer && clear_color && clear && finish &&
            read_pixels, "GLES framebuffer functions unavailable");

    unsigned texture, fbo;
    gen_textures(1, &texture);
    bind_texture(texture_2d, texture);
    image_texture(texture_2d, image);
    gen_framebuffers(1, &fbo);
    bind_framebuffer(framebuffer, fbo);
    attach_texture(framebuffer, color_attachment, texture_2d, texture, 0);
    require(check_framebuffer(framebuffer) == framebuffer_complete, "Imported framebuffer incomplete");
    clear_color(0, 1, 0, 1);
    clear(color_buffer_bit);
    finish();

    unsigned char pixel[4] = {0};
    read_pixels(8, 8, 1, 1, rgba, unsigned_byte, pixel);
    require(pixel[0] == 0 && pixel[1] == 255 && pixel[2] == 0, "Imported framebuffer GLES readback failed");

    const unsigned char *mapping = mmap(0, request.len, PROT_READ, MAP_SHARED, request.fd, 0);
    require(mapping != MAP_FAILED, "DMA-BUF mmap failed");
    struct dma_buf_sync sync = {.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
    require(ioctl(request.fd, DMA_BUF_IOCTL_SYNC, &sync) == 0, "DMA-BUF CPU access begin failed");
    const unsigned char *shared_pixel = mapping + 8 * stride + 8 * 4;
    require(shared_pixel[0] == 0 && shared_pixel[1] == 255 && shared_pixel[2] == 0,
            "DMA-BUF CPU readback failed");
    sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
    require(ioctl(request.fd, DMA_BUF_IOCTL_SYNC, &sync) == 0, "DMA-BUF CPU access end failed");
    static const char passed[] = "PowerVR shared DMA-BUF clear and CPU readback passed\n";
    write(2, passed, sizeof(passed) - 1);
    test_kms_buffer(request.fd, width, height, abgr8888, stride);

    /* Submit a new clear so the exported fence orders GPU work. */
    clear_color(0, 0, 1, 1);
    clear(color_buffer_bit);
    test_native_fence(get_proc, display, dlsym(gles, "glFlush"));
}
