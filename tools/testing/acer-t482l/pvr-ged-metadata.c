/* Carry the stock gralloc GED metadata regions across Android processes. */
#include <fcntl.h>
#include <linux/memfd.h>
#include <stdint.h>
#include <unistd.h>

extern int memfd_create(const char *, unsigned int);
extern long getrandom(void *, unsigned long, unsigned int);

enum { region_count = 10, max_region_bytes = 65536 };

struct metadata {
    uint64_t magic;
    uint64_t id;
    uint32_t size[region_count];
};

static const uint64_t metadata_magic = UINT64_C(0x5046524745440001);

int ged_ge_alloc(int count, const uint32_t *sizes)
{
    if (count != region_count || !sizes)
        return -1;

    struct metadata header = {.magic = metadata_magic};
    off_t total = sizeof(header);
    for (int i = 0; i < region_count; i++) {
        if (sizes[i] > max_region_bytes || sizes[i] % sizeof(uint32_t))
            return -1;
        header.size[i] = sizes[i];
        total += sizes[i];
    }
    if (getrandom(&header.id, sizeof(header.id), 0) != sizeof(header.id))
        return -1;

    int fd = memfd_create("pvr-gralloc-metadata", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (fd < 0)
        return -1;
    if (ftruncate(fd, total) || pwrite(fd, &header, sizeof(header), 0) != sizeof(header) ||
        fcntl(fd, F_ADD_SEALS, F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int read_header(int fd, struct metadata *header)
{
    return pread(fd, header, sizeof(*header), 0) == sizeof(*header) &&
           header->magic == metadata_magic ? 0 : -1;
}

static off_t region_offset(int fd, int region, int offset, int count)
{
    struct metadata header;
    if (region < 0 || region >= region_count || offset < 0 || count < 0 ||
        read_header(fd, &header))
        return -1;

    off_t start = sizeof(header);
    for (int i = 0; i <= region; i++) {
        if (header.size[i] > max_region_bytes)
            return -1;
        if (i < region)
            start += header.size[i];
    }
    unsigned words = header.size[region] / sizeof(uint32_t);
    if ((unsigned)offset > words || (unsigned)count > words - (unsigned)offset)
        return -1;
    return start + (off_t)offset * sizeof(uint32_t);
}

int ged_ge_get(int fd, int region, int offset, int count, uint32_t *out)
{
    off_t start = region_offset(fd, region, offset, count);
    if (start < 0 || (count && !out))
        return -1;
    size_t bytes = (size_t)count * sizeof(*out);
    return pread(fd, out, bytes, start) == (ssize_t)bytes ? 0 : -1;
}

int ged_ge_set(int fd, int region, int offset, int count, const uint32_t *in)
{
    off_t start = region_offset(fd, region, offset, count);
    if (start < 0 || (count && !in))
        return -1;
    size_t bytes = (size_t)count * sizeof(*in);
    return pwrite(fd, in, bytes, start) == (ssize_t)bytes ? 0 : -1;
}

int ged_ge_query(int fd, int what, uint64_t *id)
{
    struct metadata header;
    if (what || !id || read_header(fd, &header))
        return -1;
    *id = header.id;
    return 0;
}
