#define _GNU_SOURCE          /* versionsort */
/* v4l2_enum.c: enumerate all V4L2 devices, formats, sizes, intervals and controls. No streaming.
 * Build: gcc -O2 -Wall -o v4l2_enum v4l2_enum.c
 * Usage: ./v4l2_enum [-c] [/dev/videoN...]     -c: also list the controls */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int xioctl(int fd, unsigned long req, void *arg)
{
    int r;
    do r = ioctl(fd, req, arg); while (r < 0 && errno == EINTR);
    return r;
}

/* BOOK:role */
static const char *role(unsigned caps)
{
    if (caps & (V4L2_CAP_VIDEO_M2M | V4L2_CAP_VIDEO_M2M_MPLANE)) return "memory-to-memory";
    if (caps & (V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_CAPTURE_MPLANE)) return "capture";
    if (caps & (V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_VIDEO_OUTPUT_MPLANE)) return "output";
    if (caps & V4L2_CAP_META_CAPTURE) return "metadata";
    return "other";
}
/* BOOK:end */

/* BOOK:formats */
static void list_intervals(int fd, unsigned fourcc, unsigned w, unsigned h)
{
    struct v4l2_frmivalenum iv = { .pixel_format = fourcc, .width = w, .height = h };
    printf("  fps:");
    for (; xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &iv) == 0; iv.index++) {
        if (iv.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
            printf(" %g", (double)iv.discrete.denominator / iv.discrete.numerator);
        } else { /* stepwise or continuous: one entry */
            printf(" %g to %g", (double)iv.stepwise.max.denominator / iv.stepwise.max.numerator,
                   (double)iv.stepwise.min.denominator / iv.stepwise.min.numerator);
            break;
        }
    }
    printf("\n");
}

static void list_formats(int fd, enum v4l2_buf_type type)
{
    struct v4l2_fmtdesc f = { .type = type };
    for (; xioctl(fd, VIDIOC_ENUM_FMT, &f) == 0; f.index++) {
        printf("  %s '%.4s' %s%s%s\n", V4L2_TYPE_IS_OUTPUT(type) ? "accepts" : "produces",
               (char *)&f.pixelformat, f.description,
               f.flags & V4L2_FMT_FLAG_COMPRESSED ? " [compressed]" : "",
               f.flags & V4L2_FMT_FLAG_EMULATED ? " [converted by libv4l]" : "");
        struct v4l2_frmsizeenum s = { .pixel_format = f.pixelformat };
        for (; xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &s) == 0; s.index++) {
            if (s.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                printf("    %4ux%-4u", s.discrete.width, s.discrete.height);
                list_intervals(fd, f.pixelformat, s.discrete.width, s.discrete.height);
            } else {
                printf("    %ux%u to %ux%u, step %u/%u\n", s.stepwise.min_width,
                       s.stepwise.min_height, s.stepwise.max_width, s.stepwise.max_height,
                       s.stepwise.step_width, s.stepwise.step_height);
                break;
            }
        }
    }
}
/* BOOK:end */

/* BOOK:controls */
static void list_controls(int fd)
{
    struct v4l2_query_ext_ctrl q = { .id = V4L2_CTRL_FLAG_NEXT_CTRL };
    for (; xioctl(fd, VIDIOC_QUERY_EXT_CTRL, &q) == 0; q.id |= V4L2_CTRL_FLAG_NEXT_CTRL) {
        if (q.type == V4L2_CTRL_TYPE_CTRL_CLASS) {
            printf("  [%s]\n", q.name);
            continue;
        }
        if (q.flags & V4L2_CTRL_FLAG_DISABLED || q.type > V4L2_CTRL_TYPE_INTEGER_MENU)
            continue;
        printf("    0x%08x %-32s min=%lld max=%lld step=%llu default=%lld%s%s\n", q.id, q.name,
               q.minimum, q.maximum, q.step, q.default_value,
               q.flags & V4L2_CTRL_FLAG_READ_ONLY ? " read-only" : "",
               q.flags & V4L2_CTRL_FLAG_INACTIVE ? " inactive" : "");
        if (q.type != V4L2_CTRL_TYPE_MENU)
            continue;
        for (long long i = q.minimum; i <= q.maximum; i++) {
            struct v4l2_querymenu m = { .id = q.id, .index = i };
            if (xioctl(fd, VIDIOC_QUERYMENU, &m) == 0)       /* menus may have holes */
                printf("      %lld: %s\n", i, m.name);
        }
    }
}
/* BOOK:end */

/* BOOK:device */
static int list_device(const char *path, int controls)
{
    struct v4l2_capability c = { 0 };
    int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC); /* opening does not start the camera */
    if (fd < 0) {
        printf("%s: %s\n", path, strerror(errno));
        return 0;
    }
    if (xioctl(fd, VIDIOC_QUERYCAP, &c) < 0) {
        printf("%s: not a V4L2 device\n", path);
        close(fd);
        return 0;
    }
    /* capabilities describes the whole driver; device_caps describes this node */
    unsigned caps = c.capabilities & V4L2_CAP_DEVICE_CAPS ? c.device_caps : c.capabilities;
    printf("%s: \"%s\" driver=%s bus=%s role=%s streaming=%s\n", path, c.card, c.driver,
           c.bus_info, role(caps), caps & V4L2_CAP_STREAMING ? "yes" : "no");
    static const struct { unsigned cap; enum v4l2_buf_type type; } t[] = {
        { V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_M2M, V4L2_BUF_TYPE_VIDEO_CAPTURE },
        { V4L2_CAP_VIDEO_CAPTURE_MPLANE | V4L2_CAP_VIDEO_M2M_MPLANE,
          V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE },
        { V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_VIDEO_M2M, V4L2_BUF_TYPE_VIDEO_OUTPUT },
        { V4L2_CAP_VIDEO_OUTPUT_MPLANE | V4L2_CAP_VIDEO_M2M_MPLANE,
          V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE } };
    for (size_t i = 0; i < sizeof t / sizeof *t; i++)
        if (caps & t[i].cap)
            list_formats(fd, t[i].type);
    struct v4l2_input in = { 0 };
    for (; caps & V4L2_CAP_VIDEO_CAPTURE && xioctl(fd, VIDIOC_ENUMINPUT, &in) == 0; in.index++)
        printf("  input %u: %s%s\n", in.index, in.name,
               in.status & V4L2_IN_ST_NO_SIGNAL ? " (no signal)" : "");
    if (controls)
        list_controls(fd);
    close(fd);
    return 1;
}
/* BOOK:end */

static int is_video(const struct dirent *d) { return !strncmp(d->d_name, "video", 5); }

int main(int argc, char **argv)
{
    int controls = argc > 1 && !strcmp(argv[1], "-c"), n = 0, count;
    struct dirent **list;
    char path[300];
    if (argc > 1 + controls) {
        for (int i = 1 + controls; i < argc; i++)
            n += list_device(argv[i], controls);
        return n ? 0 : 1;
    }
    count = scandir("/sys/class/video4linux", &list, is_video, versionsort);
    for (int i = 0; i < count; i++) {
        snprintf(path, sizeof path, "/dev/%s", list[i]->d_name);
        n += list_device(path, controls);
        free(list[i]);
    }
    if (count > 0)
        free(list);
    printf("%d video devices\n", n);
    return n ? 0 : 1;
}
