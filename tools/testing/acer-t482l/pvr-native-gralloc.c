/* Exercise the stock gralloc1 HAL with an Android client-target descriptor. */
#include <fcntl.h>
#include <stdint.h>
#include <unistd.h>
#include <stdio.h>

extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int hw_get_module(const char *, const void **);
extern void _exit(int) __attribute__((noreturn));

struct hw_module;
struct hw_device {
    uint32_t tag, version;
    const struct hw_module *module;
    uint64_t reserved[12];
    int (*close)(struct hw_device *);
};
struct hw_module_methods {
    int (*open)(const struct hw_module *, const char *, struct hw_device **);
};
struct hw_module {
    uint32_t tag;
    uint16_t module_version, hal_version;
    const char *id, *name, *author;
    struct hw_module_methods *methods;
};
struct gralloc1_device {
    struct hw_device common;
    void (*get_capabilities)(struct gralloc1_device *, uint32_t *, int32_t *);
    void *(*get_function)(struct gralloc1_device *, int32_t);
};
struct native_handle {
    int version, num_fds, num_ints;
    int data[];
};

static void result(const char *operation, int status)
{
    if (status) {
        dprintf(2, "%s: %d\n", operation, status);
        _exit(2);
    }
}

void run(void)
{
    const void *hal = 0;
    result("Find stock gralloc", hw_get_module("gralloc", &hal));
    const struct hw_module *module = hal;
    struct hw_device *common = 0;
    result("Open gralloc1", module->methods->open(module, "gralloc", &common));
    struct gralloc1_device *device = (void *)common;
    int (*create)(struct gralloc1_device *, uint64_t *) = device->get_function(device, 2);
    int (*destroy)(struct gralloc1_device *, uint64_t) = device->get_function(device, 3);
    int (*consumer)(struct gralloc1_device *, uint64_t, uint64_t) = device->get_function(device, 4);
    int (*dimensions)(struct gralloc1_device *, uint64_t, uint32_t, uint32_t) = device->get_function(device, 5);
    int (*format)(struct gralloc1_device *, uint64_t, int32_t) = device->get_function(device, 6);
    int (*producer)(struct gralloc1_device *, uint64_t, uint64_t) = device->get_function(device, 7);
    int (*stride)(struct gralloc1_device *, const struct native_handle *, uint32_t *) = device->get_function(device, 13);
    int (*allocate)(struct gralloc1_device *, uint32_t, const uint64_t *, const struct native_handle **) =
        device->get_function(device, 14);
    int (*release)(struct gralloc1_device *, const struct native_handle *) = device->get_function(device, 16);
    result("Resolve gralloc1 methods", !(create && destroy && consumer && dimensions && format &&
                                        producer && stride && allocate && release));

    uint64_t descriptor;
    result("Create descriptor", create(device, &descriptor));
    result("Set dimensions", dimensions(device, descriptor, 800, 1280));
    result("Set RGBA8888 format", format(device, descriptor, 1));
    result("Set GPU render target usage", producer(device, descriptor, 1u << 9));
    result("Set compositor client target usage", consumer(device, descriptor, (1u << 11) | (1u << 12)));
    const struct native_handle *buffer = 0;
    result("Allocate compositor client target", allocate(device, 1, &descriptor, &buffer));
    result("Invalid returned native handle", !buffer || buffer->num_fds < 1 ||
           buffer->num_ints < 0 || buffer->num_fds > 8 || buffer->num_ints > 256);
    uint32_t pixels;
    result("Query gralloc stride", stride(device, buffer, &pixels));
    dprintf(2, "Native handle: %d fds, %d ints, plane 0 fd %d, stride %u pixels\n",
            buffer->num_fds, buffer->num_ints, buffer->data[0], pixels);
    void *drm = dlopen("/vendor/lib64/libdrm.so", 2);
    int (*import)(int, int, unsigned *) = drm ? dlsym(drm, "drmPrimeFDToHandle") : 0;
    int (*add_fb)(int, unsigned, unsigned, unsigned, const unsigned *,
                  const unsigned *, const unsigned *, unsigned *, unsigned) =
        drm ? dlsym(drm, "drmModeAddFB2") : 0;
    int (*remove_fb)(int, unsigned) = drm ? dlsym(drm, "drmModeRmFB") : 0;
    int card = open("/dev/dri/card1", O_RDWR | O_CLOEXEC);
    result("Open MediaTek DRM PRIME interface", card < 0 || !import || !add_fb || !remove_fb);
    unsigned framebuffers = 0;
    const unsigned abgr8888 = 'A' | ('B' << 8) | ('2' << 16) | ('4' << 24);
    const unsigned pitches[4] = {pixels * 4};
    const unsigned offsets[4] = {0};
    for (int i = 0; i < buffer->num_fds; i++) {
        unsigned handle = 0;
        int fd = buffer->data[i];
        int status = fd >= 0 ? import(card, fd, &handle) : -1;
        dprintf(2, "Native handle slot %d: fd %d, MediaTek PRIME import %d\n", i, fd, status);
        if (!status) {
            const unsigned handles[4] = {handle};
            unsigned fb;
            int registered = add_fb(card, 800, 1280, abgr8888, handles, pitches,
                                    offsets, &fb, 0);
            dprintf(2, "Native handle slot %d: DMA-BUF size %lld, framebuffer registration %d\n",
                    i, (long long)lseek(fd, 0, SEEK_END), registered);
            if (!registered) {
                result("Remove test framebuffer", remove_fb(card, fb));
                framebuffers++;
            }
        }
    }
    close(card);
    if (buffer->num_fds + buffer->num_ints > 7)
        dprintf(2, "Existing HWC assumed pitch field at offset 40: %d (expected %u bytes)\n",
                buffer->data[7], pixels * 4);
    result("Release client target", release(device, buffer));
    result("Destroy descriptor", destroy(device, descriptor));
    result("Close gralloc device", common->close(common));
    result("Native handle backs a MediaTek framebuffer", !framebuffers);
    _exit(0);
}

__asm__(".text\n.global _start\n_start:\nbl run\n");
