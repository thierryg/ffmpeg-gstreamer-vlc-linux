/* udmabuf.c: two ways to allocate a DMA-BUF from user space, and the cache synchronization.
 *   /dev/udmabuf          turns pages of a memfd into a DMA-BUF (software decoder to compositor)
 *   /dev/dma_heap/system  allocates pages for sharing (camera, codec, display)
 *   cc udmabuf.c -o udmabuf        needs access to both device nodes, in general root */
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <linux/udmabuf.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

enum { SIZE = 1920 * 1080 * 3 / 2 / 4096 * 4096 + 4096 };       /* NV12, whole pages */

/* BOOK:sync */
static void cpu_access(int fd, int begin, int write)
{
    struct dma_buf_sync s = {
        .flags = (begin ? DMA_BUF_SYNC_START : DMA_BUF_SYNC_END) |
                 (write ? DMA_BUF_SYNC_WRITE : DMA_BUF_SYNC_READ)};
    if (ioctl(fd, DMA_BUF_IOCTL_SYNC, &s))
        perror("DMA_BUF_IOCTL_SYNC");
}
/* BOOK:end */

/* BOOK:udmabuf */
static int from_memfd(unsigned char **ram)
{
    int mem = memfd_create("frame", MFD_ALLOW_SEALING), dev = open("/dev/udmabuf", O_RDWR);
    if (mem < 0 || dev < 0) { perror("/dev/udmabuf"); return -1; }
    ftruncate(mem, SIZE);
    fcntl(mem, F_ADD_SEALS, F_SEAL_SHRINK);                     /* required: the size is fixed */
    *ram = mmap(NULL, SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
    struct udmabuf_create c = {.memfd = mem, .flags = UDMABUF_FLAGS_CLOEXEC, .offset = 0,
            .size = SIZE};
    int fd = ioctl(dev, UDMABUF_CREATE, &c);
    if (fd < 0) perror("UDMABUF_CREATE");
    close(dev); close(mem);
    return fd;
}
/* BOOK:end */

/* BOOK:heap */
static int from_heap(const char *heap)
{
    int dev = open(heap, O_RDWR);
    if (dev < 0) { perror(heap); return -1; }
    struct dma_heap_allocation_data a = {.len = SIZE, .fd_flags = O_RDWR | O_CLOEXEC};
    int r = ioctl(dev, DMA_HEAP_IOCTL_ALLOC, &a);
    if (r) perror("DMA_HEAP_IOCTL_ALLOC");
    close(dev);
    return r ? -1 : (int)a.fd;
}
/* BOOK:end */

int main(void)
{
    unsigned char *ram = NULL;
    int bad = 0, fd = from_memfd(&ram);
    if (fd < 0) return 1;
    unsigned char *view = mmap(NULL, SIZE, PROT_READ, MAP_SHARED, fd, 0);
    cpu_access(fd, 1, 1);
    memset(ram, 0x5a, SIZE);                                    /* the software decoder writes */
    cpu_access(fd, 0, 1);
    printf("udmabuf: %d bytes, written in the memfd, read in the DMA-BUF: 0x%02x\n", SIZE, view[SIZE / 2]);
    bad |= view[SIZE / 2] != 0x5a;
    munmap(view, SIZE); munmap(ram, SIZE); close(fd);

    if ((fd = from_heap("/dev/dma_heap/system")) < 0) return 1;
    view = mmap(NULL, SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    cpu_access(fd, 1, 1);
    view[123] = 42;
    cpu_access(fd, 0, 1);
    ioctl(fd, DMA_BUF_SET_NAME, "demo-frame");                  /* visible in bufinfo */
    FILE *f = fopen("/sys/kernel/debug/dma_buf/bufinfo", "r");
    char line[256];
    printf("dma_heap: %d bytes. bufinfo:\n", SIZE);
    while (f && fgets(line, sizeof line, f))
        printf("  %s", line);
    if (f) fclose(f);
    munmap(view, SIZE); close(fd);
    return bad;
}
