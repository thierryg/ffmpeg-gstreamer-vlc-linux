/* va_scale.c: the complete life of a VA-API operation, without FFmpeg or GStreamer.
 * Uploads a synthetic NV12 picture, scales it on the video engine, reads it back, checks it.
 *   cc va_scale.c -o va_scale $(pkg-config --cflags --libs libva libva-drm)
 *   ./va_scale [/dev/dri/renderD128] */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <va/va.h>
#include <va/va_drm.h>
#include <va/va_vpp.h>

#define CHECK(call) do { VAStatus s_ = (call); if (s_ != VA_STATUS_SUCCESS) { \
    fprintf(stderr, "%s: %s\n", #call, vaErrorStr(s_)); exit(1); } } while (0)
enum { SW = 1920, SH = 1080, DW = 640, DH = 360 };

/* the test picture: a horizontal luma ramp, constant chroma */
static unsigned char ramp(int x, int w) { return 16 + 219 * x / (w - 1); }

/* BOOK:map */
/* CPU access: an image describes the layout (pitches, offsets), a buffer holds the data. */
static void fill(VADisplay dpy, VASurfaceID s)
{
    VAImage img;
    unsigned char *p;
    CHECK(vaDeriveImage(dpy, s, &img));               /* direct view; may fail: then vaPutImage */
    CHECK(vaMapBuffer(dpy, img.buf, (void **)&p));
    for (int y = 0; y < SH; y++)
        for (int x = 0; x < SW; x++)
            p[img.offsets[0] + y * img.pitches[0] + x] = ramp(x, SW);
    for (int y = 0; y < SH / 2; y++)
        for (int x = 0; x < SW; x++)
            p[img.offsets[1] + y * img.pitches[1] + x] = x & 1 ? 160 : 100;
    CHECK(vaUnmapBuffer(dpy, img.buf));
    CHECK(vaDestroyImage(dpy, img.image_id));
}
/* BOOK:end */

static int max_error(VADisplay dpy, VASurfaceID s)
{
    VAImageFormat f = {.fourcc = VA_FOURCC_NV12, .byte_order = VA_LSB_FIRST, .bits_per_pixel = 12};
    VAImage img;
    unsigned char *p;
    int worst = 0;
    CHECK(vaCreateImage(dpy, &f, DW, DH, &img));      /* linear copy, cached memory */
    CHECK(vaGetImage(dpy, s, 0, 0, DW, DH, img.image_id));
    CHECK(vaMapBuffer(dpy, img.buf, (void **)&p));
    for (int y = 0; y < DH; y++)
        for (int x = 4; x < DW - 4; x++) {
            int e = abs(p[img.offsets[0] + y * img.pitches[0] + x] - ramp(x, DW));
            if (e > worst) worst = e;
        }
    CHECK(vaUnmapBuffer(dpy, img.buf));
    CHECK(vaDestroyImage(dpy, img.image_id));
    return worst;
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

int main(int argc, char **argv)
{
    const char *node = argc > 1 ? argv[1] : "/dev/dri/renderD128";
    int fd = open(node, O_RDWR | O_CLOEXEC), major, minor;
    if (fd < 0) { perror(node); return 1; }
    VADisplay dpy = vaGetDisplayDRM(fd);
    vaSetInfoCallback(dpy, NULL, NULL);
    CHECK(vaInitialize(dpy, &major, &minor));

    /* BOOK:process */
    VAConfigID cfg;
    VAContextID ctx;
    VASurfaceID src, dst;
    VAConfigAttrib rt = {.type = VAConfigAttribRTFormat, .value = VA_RT_FORMAT_YUV420};
    CHECK(vaCreateConfig(dpy, VAProfileNone, VAEntrypointVideoProc, &rt, 1, &cfg));
    CHECK(vaCreateSurfaces(dpy, VA_RT_FORMAT_YUV420, SW, SH, &src, 1, NULL, 0));
    CHECK(vaCreateSurfaces(dpy, VA_RT_FORMAT_YUV420, DW, DH, &dst, 1, NULL, 0));
    CHECK(vaCreateContext(dpy, cfg, DW, DH, VA_PROGRESSIVE, &dst, 1, &ctx));
    fill(dpy, src);

    VAProcPipelineParameterBuffer pp = {.surface = src, .filter_flags = VA_FILTER_SCALING_HQ};
    VABufferID buf;
    double t0 = now();
    CHECK(vaCreateBuffer(dpy, ctx, VAProcPipelineParameterBufferType, sizeof pp, 1, &pp, &buf));
    CHECK(vaBeginPicture(dpy, ctx, dst));             /* which surface receives the result */
    CHECK(vaRenderPicture(dpy, ctx, &buf, 1));        /* parameters; for a decoder: slices too */
    CHECK(vaEndPicture(dpy, ctx));                    /* submits the job to the kernel, returns */
    double t1 = now();
    CHECK(vaSyncSurface(dpy, dst));                   /* waits for the hardware */
    double t2 = now();
    CHECK(vaDestroyBuffer(dpy, buf));
    /* BOOK:end */

    int err = max_error(dpy, dst);
    printf("%dx%d -> %dx%d: submit %.2f ms, wait %.2f ms, largest luma error %d\n",
           SW, SH, DW, DH, t1 - t0, t2 - t1, err);
    vaDestroyContext(dpy, ctx);
    vaDestroySurfaces(dpy, &src, 1);
    vaDestroySurfaces(dpy, &dst, 1);
    vaDestroyConfig(dpy, cfg);
    vaTerminate(dpy);
    close(fd);
    return err > 4;
}
