/*
 * Process-local ION adapter for the stock PowerVR gralloc probe.
 * Only ordinary buffers are supported. Legacy secure, physical-address,
 * and MediaTek-specific mapping requests must fail explicitly.
 */
extern int open(const char *, int, ...);
extern int close(int);
extern int fcntl(int, int, ...);
extern int ioctl(int, unsigned long, ...);
extern int *__errno(void);

enum {
    read_write = 2,
    close_on_exec = 02000000,
    duplicate_close_on_exec = 1030,
    unsupported = 95,
    bad_address = 14,
    system_heap = 1 << 0,
    multimedia_heap = 1 << 10,
    cached_flags = 3,
    zero_initialize = 1 << 16,
};

struct dma_heap_allocation {
    unsigned long long length;
    unsigned int fd;
    unsigned int fd_flags;
    unsigned long long heap_flags;
};

#define DMA_HEAP_ALLOC 0xc0184800UL

int ion_open(void)
{
    return open("/dev/dma_heap/system", read_write | close_on_exec);
}

int mt_ion_open(const char *name)
{
    (void)name;
    return ion_open();
}

int ion_close(int fd)
{
    return close(fd);
}

int ion_alloc_fd(int fd, unsigned long length, unsigned long alignment,
                 unsigned int heaps, unsigned int flags, int *buffer_fd)
{
    if (!length || !buffer_fd)
        return -bad_address;
    if (!(heaps & (system_heap | multimedia_heap)) ||
        heaps & ~(system_heap | multimedia_heap) ||
        flags & ~(cached_flags | zero_initialize) || alignment > 4096)
        return -unsupported;

    struct dma_heap_allocation request = {
        .length = length,
        .fd_flags = read_write | close_on_exec,
    };
    if (ioctl(fd, DMA_HEAP_ALLOC, &request) < 0)
        return -*__errno();
    *buffer_fd = request.fd;
    return 0;
}

/* A legacy ION handle is represented by an owned DMA-BUF descriptor. */
int ion_alloc(int fd, unsigned long length, unsigned long alignment,
              unsigned int heaps, unsigned int flags, int *handle)
{
    return ion_alloc_fd(fd, length, alignment, heaps, flags, handle);
}

int ion_import(int fd, int buffer_fd, int *handle)
{
    (void)fd;
    if (!handle)
        return -bad_address;
    int copied_fd = fcntl(buffer_fd, duplicate_close_on_exec, 0);
    if (copied_fd < 0)
        return -*__errno();
    *handle = copied_fd;
    return 0;
}

int ion_free(int fd, int handle)
{
    (void)fd;
    return close(handle) < 0 ? -*__errno() : 0;
}

int ion_custom_ioctl(int fd, unsigned int command, void *argument)
{
    (void)fd;
    (void)command;
    (void)argument;
    return -unsupported;
}
