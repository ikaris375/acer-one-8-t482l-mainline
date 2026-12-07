/*
 * Process-local ION adapter for the stock PowerVR gralloc probe.
 * Only ordinary buffers are supported. Legacy secure, physical-address,
 * and MediaTek-specific mapping requests must fail explicitly.
 */
extern int open(const char *, int, ...);
extern int close(int);
extern int fcntl(int, int, ...);
extern long syscall(long, ...);
extern int *__errno(void);

#if defined(__aarch64__)
#define NR_IOCTL 29
#else
#define NR_IOCTL 54
#endif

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
    ion_cmd_system = 0,
    ion_sys_set_client_name = 4,
};

struct dma_heap_allocation {
    unsigned long long length;
    unsigned int fd;
    unsigned int fd_flags;
    unsigned long long heap_flags;
};

#define DMA_HEAP_ALLOC 0xc0184800UL
#define ION_IOC_FREE_PROBE 0xc0044901UL
#define ION_IOC_CUSTOM 0xc0104906UL
#define ION_IOC_HEAP_QUERY 0xc0184908UL

struct ion_heap_data_compat {
    char name[32];
    unsigned int type;
    unsigned int heap_id;
    unsigned int reserved[3];
};

struct ion_heap_query_compat {
    unsigned int count;
    unsigned int reserved0;
    unsigned long long heaps;
    unsigned int reserved[2];
};

struct ion_custom_data_compat {
    unsigned int command;
    unsigned int padding;
    unsigned long long argument;
};

static int ion_compat_ioctl(unsigned long request, void *argument)
{
    if (request == ION_IOC_FREE_PROBE) {
        /* Ask gralloc to use the DMA-heap compatible query path. */
        *__errno() = 25; /* ENOTTY */
        return -1;
    }

    if (request == ION_IOC_HEAP_QUERY) {
        struct ion_heap_query_compat *query = argument;

        if (!query) {
            *__errno() = 14; /* EFAULT */
            return -1;
        }
        query->count = 1;
        if (query->heaps) {
            struct ion_heap_data_compat *heap =
                (void *)(unsigned long)query->heaps;

            for (unsigned int i = 0; i < 32; i++)
                heap->name[i] = 0;
            heap->name[0] = 's';
            heap->name[1] = 'y';
            heap->name[2] = 's';
            heap->name[3] = 't';
            heap->name[4] = 'e';
            heap->name[5] = 'm';
            heap->type = 0; /* ION_HEAP_TYPE_SYSTEM */
            heap->heap_id = 0;
            heap->reserved[0] = 0;
            heap->reserved[1] = 0;
            heap->reserved[2] = 0;
        }
        return 0;
    }

    if (request == ION_IOC_CUSTOM && argument) {
        struct ion_custom_data_compat *custom = argument;
        const unsigned int *sys_command =
            (const void *)(unsigned long)custom->argument;

        if (custom->command == ion_cmd_system && sys_command &&
            *sys_command == ion_sys_set_client_name)
            return 0;
        *__errno() = 25; /* ENOTTY */
        return -1;
    }

    return 1; /* not an ION compatibility ioctl */
}

/*
 * The legacy gralloc issues a few ION ioctls directly on the descriptor
 * returned by mt_ion_open(). Intercept only those compatibility requests;
 * pass DMA-heap, DMA-BUF, DRM and all other ioctls to the real kernel syscall.
 */
int ioctl(int fd, unsigned long request, ...)
{
    __builtin_va_list ap;
    void *argument = 0;
    unsigned long size = (request >> 16) & 0x3fff;
    int handled;

    if (size) {
        __builtin_va_start(ap, request);
        argument = __builtin_va_arg(ap, void *);
        __builtin_va_end(ap);
    }

    handled = ion_compat_ioctl(request, argument);
    if (handled != 1)
        return handled;

    return (int)syscall(NR_IOCTL, fd, request, argument);
}

int ion_open(void)
{
    return open("/dev/dma_heap/system", read_write | close_on_exec);
}

int mt_ion_open(const char *name)
{
    (void)name;
    return open("/dev/ion", read_write | close_on_exec);
}

int ion_close(int fd)
{
    return close(fd);
}

int ion_alloc_fd(int fd, unsigned long length, unsigned long alignment,
                 unsigned int heaps, unsigned int flags, int *buffer_fd)
{
    int heap_fd;
    int result;

    (void)fd;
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
    heap_fd = ion_open();
    if (heap_fd < 0)
        return -*__errno();
    result = ioctl(heap_fd, DMA_HEAP_ALLOC, &request);
    if (result < 0)
        result = -*__errno();
    else
        result = 0;
    close(heap_fd);
    if (result)
        return result;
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

    /*
     * The MTK gralloc1 HAL sends this bookkeeping request while opening the
     * device. It does not affect allocation semantics, so accept it without
     * forwarding an ION ioctl to the DMA-heap fd. All other vendor-specific
     * requests remain unsupported until their DMA-BUF equivalents exist.
     */
    if (command == ion_cmd_system && argument &&
        *(const unsigned int *)argument == ion_sys_set_client_name)
        return 0;

    return -unsupported;
}
