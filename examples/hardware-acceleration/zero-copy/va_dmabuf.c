/* va_dmabuf.c: prove that two VA-API displays share one buffer through a DMA-BUF.
 * Display A exports a surface as file descriptors, display B imports them. A picture written
 * through B is read through A, and the reverse.
 *   cc va_dmabuf.c -o va_dmabuf $(pkg-config --cflags --libs libva libva-drm libdrm) */
#include <errno.h>
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <va/va.h>
#include <va/va_drm.h>
#include <va/va_drmcommon.h>

#define CHECK(call) do { VAStatus s_ = (call); if (s_ != VA_STATUS_SUCCESS) { \
    fprintf(stderr, "%s: %s\n", #call, vaErrorStr(s_)); exit(1); } } while (0)
enum { W = 1280, H = 720 };
static VAImageFormat nv12 = {.fourcc = VA_FOURCC_NV12, .byte_order = VA_LSB_FIRST,
                             .bits_per_pixel = 12};

static VADisplay open_display(const char *node)
{
    int a, b, fd = open(node, O_RDWR | O_CLOEXEC);
    if (fd < 0) { perror(node); exit(1); }
    VADisplay d = vaGetDisplayDRM(fd);
    vaSetInfoCallback(d, NULL, NULL);
    CHECK(vaInitialize(d, &a, &b));
    return d;
}

static void put_value(VADisplay d, VASurfaceID s, int luma)
{
    VAImage img;
    void *p;
    CHECK(vaCreateImage(d, &nv12, W, H, &img));
    CHECK(vaMapBuffer(d, img.buf, &p));
    memset(p, luma, img.data_size);
    CHECK(vaUnmapBuffer(d, img.buf));
    CHECK(vaPutImage(d, s, img.image_id, 0, 0, W, H, 0, 0, W, H));
    CHECK(vaSyncSurface(d, s));
    CHECK(vaDestroyImage(d, img.image_id));
}

static int get_value(VADisplay d, VASurfaceID s)
{
    VAImage img;
    unsigned char *p;
    CHECK(vaCreateImage(d, &nv12, W, H, &img));
    CHECK(vaGetImage(d, s, 0, 0, W, H, img.image_id));
    CHECK(vaMapBuffer(d, img.buf, (void **)&p));
    int v = p[img.offsets[0] + 100 * img.pitches[0] + 100];
    CHECK(vaUnmapBuffer(d, img.buf));
    CHECK(vaDestroyImage(d, img.image_id));
    return v;
}

int main(int argc, char **argv)
{
    const char *node = argc > 1 ? argv[1] : "/dev/dri/renderD128";
    VADisplay a = open_display(node), b = open_display(node);
    VASurfaceID sa, sb;

    /* BOOK:export */
    VASurfaceAttrib fmt = {.type = VASurfaceAttribPixelFormat,
            .flags = VA_SURFACE_ATTRIB_SETTABLE,
                           .value = {.type = VAGenericValueTypeInteger,
                                   .value.i = VA_FOURCC_NV12}};
    CHECK(vaCreateSurfaces(a, VA_RT_FORMAT_YUV420, W, H, &sa, 1, &fmt, 1));
    VADRMPRIMESurfaceDescriptor d;
    CHECK(vaExportSurfaceHandle(a, sa, VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2,
                                VA_EXPORT_SURFACE_READ_WRITE
                                        | VA_EXPORT_SURFACE_COMPOSED_LAYERS, &d));
    printf("exported %.4s %ux%u: %u object(s), %u layer(s)\n", (char *)&d.fourcc, d.width,
            d.height,
           d.num_objects, d.num_layers);
    for (unsigned i = 0; i < d.num_objects; i++)
        printf("  object %u: fd %d, %u bytes, modifier 0x%llx\n", i, d.objects[i].fd,
               d.objects[i].size, (unsigned long long)d.objects[i].drm_format_modifier);
    for (unsigned p = 0; p < d.layers[0].num_planes; p++)
        printf("  plane %u: object %u, offset %u, pitch %u\n", p, d.layers[0].object_index[p],
               d.layers[0].offset[p], d.layers[0].pitch[p]);
    /* BOOK:end */

    /* BOOK:import */
    VASurfaceAttrib in[] = {
        {.type = VASurfaceAttribMemoryType, .flags = VA_SURFACE_ATTRIB_SETTABLE,
         .value = {.type = VAGenericValueTypeInteger,
                   .value.i = VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2}},
        {.type = VASurfaceAttribExternalBufferDescriptor, .flags = VA_SURFACE_ATTRIB_SETTABLE,
         .value = {.type = VAGenericValueTypePointer, .value.p = &d}},
    };
    /* no copy: same pages */
    CHECK(vaCreateSurfaces(b, VA_RT_FORMAT_YUV420, W, H, &sb, 1, in, 2));
    put_value(b, sb, 77);
    int va = get_value(a, sa);
    put_value(a, sa, 200);
    int vb = get_value(b, sb);
    printf("written by B: 77, read by A: %d;  written by A: 200, read by B: %d\n", va, vb);
    /* BOOK:end */

    /* BOOK:cpu */
    unsigned char *m = mmap(NULL, d.objects[0].size, PROT_READ, MAP_SHARED, d.objects[0].fd, 0);
    if (m == MAP_FAILED) {
        printf("mmap of the DMA-BUF refused: %s\n", strerror(errno));
    } else {  /* the bytes are in tiled order unless the modifier is 0 */
        struct dma_buf_sync s = {.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
        ioctl(d.objects[0].fd, DMA_BUF_IOCTL_SYNC, &s);
        printf("mmap of the DMA-BUF: byte 4096 = %d\n", m[4096]);
        s.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
        ioctl(d.objects[0].fd, DMA_BUF_IOCTL_SYNC, &s);
        munmap(m, d.objects[0].size);
    }
    struct stat st;
    fstat(d.objects[0].fd, &st);  /* the inode identifies the buffer, not the descriptor */
    printf("identity of the buffer: inode %lu\n", (unsigned long)st.st_ino);
    /* BOOK:end */
    for (unsigned i = 0; i < d.num_objects; i++)
        close(d.objects[i].fd);           /* the surfaces keep their own reference */
    vaDestroySurfaces(b, &sb, 1);
    vaDestroySurfaces(a, &sa, 1);
    vaTerminate(b); vaTerminate(a);
    int ok = va == 77 && vb == 200;
    puts(ok ? "PASS: one memory, two displays" : "FAIL");
    return !ok;
}
