/* va_enum.c: list what a VA-API driver exposes: profiles, entry points, attributes, surface formats.
 *   cc va_enum.c -o va_enum $(pkg-config --cflags --libs libva libva-drm)
 *   ./va_enum [/dev/dri/renderD128] [-f]        -f: also the surface formats of each configuration */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <va/va.h>
#include <va/va_drm.h>
#include <va/va_drmcommon.h>
#include <va/va_str.h>

#define CHECK(call) do { VAStatus s_ = (call); if (s_ != VA_STATUS_SUCCESS) { \
    fprintf(stderr, "%s: %s\n", #call, vaErrorStr(s_)); exit(1); } } while (0)

struct name { unsigned bit; const char *name; };
static const struct name rt_names[] = {
    {VA_RT_FORMAT_YUV420, "420"}, {VA_RT_FORMAT_YUV420_10, "420/10"}, {VA_RT_FORMAT_YUV420_12, "420/12"},
    {VA_RT_FORMAT_YUV422, "422"}, {VA_RT_FORMAT_YUV422_10, "422/10"}, {VA_RT_FORMAT_YUV444, "444"},
    {VA_RT_FORMAT_YUV444_10, "444/10"}, {VA_RT_FORMAT_RGB32, "RGB32"}, {0, NULL},
}, rc_names[] = {
    {VA_RC_CQP, "CQP"}, {VA_RC_CBR, "CBR"}, {VA_RC_VBR, "VBR"}, {VA_RC_ICQ, "ICQ"},
    {VA_RC_QVBR, "QVBR"}, {VA_RC_AVBR, "AVBR"}, {VA_RC_VCM, "VCM"}, {0, NULL},
};

static void print_bits(unsigned v, const struct name *t)
{
    for (; t->name; t++)
        if (v & t->bit)
            printf(" %s", t->name);
}

/* BOOK:formats */
/* The pixel formats of the surfaces depend on the configuration: create it, then ask. */
static void surface_formats(VADisplay dpy, VAProfile p, VAEntrypoint e)
{
    VAConfigID cfg;
    unsigned n = 0;
    if (vaCreateConfig(dpy, p, e, NULL, 0, &cfg) != VA_STATUS_SUCCESS)
        return;                                       /* needs attributes, for example Stats */
    vaQuerySurfaceAttributes(dpy, cfg, NULL, &n);
    VASurfaceAttrib *a = calloc(n + 1, sizeof *a);
    if (vaQuerySurfaceAttributes(dpy, cfg, a, &n) != VA_STATUS_SUCCESS)
        n = 0;                                        /* optional: not implemented for all */
    printf("      surfaces:");
    for (unsigned i = 0; i < n; i++) {
        unsigned v = a[i].value.value.i;
        if (a[i].type == VASurfaceAttribPixelFormat)
            printf(" %.4s", (char *)&v);
        else if (a[i].type == VASurfaceAttribMemoryType)
            printf(" [memory types 0x%x%s]", v,
                   v & VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2 ? ": DRM PRIME 2" : "");
    }
    printf("\n");
    free(a);
    CHECK(vaDestroyConfig(dpy, cfg));
}
/* BOOK:end */

int main(int argc, char **argv)
{
    const char *node = "/dev/dri/renderD128";
    int formats = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-f")) formats = 1; else node = argv[i];

    /* BOOK:enum */
    int fd = open(node, O_RDWR | O_CLOEXEC);  /* a render node: no display server needed */
    if (fd < 0) { perror(node); return 1; }
    VADisplay dpy = vaGetDisplayDRM(fd);
    vaSetInfoCallback(dpy, NULL, NULL);               /* silence the "libva info" lines */
    int major, minor;
    CHECK(vaInitialize(dpy, &major, &minor));
    printf("%s: VA-API %d.%d, %s\n", node, major, minor, vaQueryVendorString(dpy));

    int np = vaMaxNumProfiles(dpy), ne;
    VAProfile *prof = malloc(np * sizeof *prof);
    VAEntrypoint *ep = malloc(vaMaxNumEntrypoints(dpy) * sizeof *ep);
    CHECK(vaQueryConfigProfiles(dpy, prof, &np));
    for (int i = 0; i < np; i++) {
        CHECK(vaQueryConfigEntrypoints(dpy, prof[i], ep, &ne));
        printf("%s\n", vaProfileStr(prof[i]) + strlen("VAProfile"));
        for (int j = 0; j < ne; j++) {
            VAConfigAttrib a[] = {
                {.type = VAConfigAttribRTFormat},
                {.type = VAConfigAttribMaxPictureWidth}, {.type = VAConfigAttribMaxPictureHeight},
                {.type = VAConfigAttribRateControl}, {.type = VAConfigAttribEncMaxRefFrames},
            };
            CHECK(vaGetConfigAttributes(dpy, prof[i], ep[j], a, 5));
            printf("  %-11s", vaEntrypointStr(ep[j]) + strlen("VAEntrypoint"));
            if (a[1].value != VA_ATTRIB_NOT_SUPPORTED)
                printf(" max %ux%u", a[1].value, a[2].value);
            print_bits(a[0].value, rt_names);
            if (a[3].value != VA_ATTRIB_NOT_SUPPORTED) {
                printf(" | rate control:");
                print_bits(a[3].value, rc_names);
            }
            if (a[4].value != VA_ATTRIB_NOT_SUPPORTED)
                printf(" | refs L0=%u L1=%u", a[4].value & 0xffff, a[4].value >> 16);
            printf("\n");
            if (formats)
                surface_formats(dpy, prof[i], ep[j]);
        }
    }
    /* BOOK:end */
    int ni = vaMaxNumImageFormats(dpy);
    VAImageFormat *img = malloc(ni * sizeof *img);
    CHECK(vaQueryImageFormats(dpy, img, &ni));
    printf("image formats for CPU access:");
    for (int i = 0; i < ni; i++)
        printf(" %.4s", (char *)&img[i].fourcc);
    printf("\n");
    free(img); free(ep); free(prof);
    vaTerminate(dpy);
    close(fd);
    return 0;
}
