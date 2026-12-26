/* video.c: capture devices of V4L2. For each pixel format: largest size and its best frame rate.
 * gcc -std=gnu17 -O2 -Wall -o video video.c */
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int xioctl(int fd, unsigned long request, void *arg)
{
    int r;
    do
        r = ioctl(fd, request, arg);
    while (r < 0 && errno == EINTR);     /* a signal arrived: not an error */
    return r;
}

// BOOK:video
static void format(int fd, __u32 fourcc, const char *sep)
{
    __u32 w = 0, h = 0;
    double fps = 0;
    for (struct v4l2_frmsizeenum s = { .pixel_format = fourcc };
         xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &s) == 0; s.index++) {
        int d = s.type == V4L2_FRMSIZE_TYPE_DISCRETE;           /* or one range: stepwise */
        __u32 sw = d ? s.discrete.width : s.stepwise.max_width;
        __u32 sh = d ? s.discrete.height : s.stepwise.max_height;
        if ((__u64)sw * sh > (__u64)w * h)
            w = sw, h = sh;
        if (!d)
            break;
    }
    for (struct v4l2_frmivalenum i = { .pixel_format = fourcc, .width = w, .height = h };
         xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &i) == 0; i.index++) {
        /* An interval is a time: the SMALLEST one is the highest rate. */
        struct v4l2_fract f = i.type == V4L2_FRMIVAL_TYPE_DISCRETE ? i.discrete : i.stepwise.min;
        if (f.numerator && (double)f.denominator / f.numerator > fps)
            fps = (double)f.denominator / f.numerator;
        if (i.type != V4L2_FRMIVAL_TYPE_DISCRETE)
            break;
    }
    /* Bit 31 of the code means "the same format, big-endian": it is not a letter. */
    printf("%s\"%c%c%c%c%s\":\"%ux%u@%.2f\"", sep, fourcc & 127, fourcc >> 8 & 127,
           fourcc >> 16 & 127, fourcc >> 24 & 127, fourcc >> 31 ? "-BE" : "", w, h, fps);
}
// BOOK:end

int main(void)
{
    glob_t g;
    if (glob("/dev/video*", 0, NULL, &g))
        return 0;
    for (size_t n = 0; n < g.gl_pathc; n++) {
        struct v4l2_capability c;
        int fd = open(g.gl_pathv[n], O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        if (xioctl(fd, VIDIOC_QUERYCAP, &c) == 0
            && c.device_caps & (V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_CAPTURE_MPLANE)) {
            struct v4l2_fmtdesc f = { .type = c.device_caps & V4L2_CAP_VIDEO_CAPTURE ?
                V4L2_BUF_TYPE_VIDEO_CAPTURE : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
            printf("{\"device\":\"%s\",\"driver\":\"%s\",\"card\":\"%s\",\"formats\":{",
                   g.gl_pathv[n], c.driver, c.card);
            for (; xioctl(fd, VIDIOC_ENUM_FMT, &f) == 0; f.index++)
                format(fd, f.pixelformat, f.index ? "," : "");
            puts("}}");
        }
        close(fd);
    }
    globfree(&g);
    return 0;
}
