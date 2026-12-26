/* m2m_encode.c: drive a stateful V4L2 encoder (one device node, two queues), then drain it.
 *   m2m_encode DEVICE OUTPUT [FOURCC of the codec, default FWHT] [frames]
 * Tested with vicodec. On a SoC, use H264 or HEVC; multi-planar drivers need the _MPLANE types. */
#include "../zero-copy/v4l2.h"
#include <poll.h>

enum { W = 640, H = 480 };

static void draw(unsigned char *p, struct v4l2_pix_format f, int n)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            p[y * f.bytesperline + x] = x + y + 4 * n;
    memset(p + f.bytesperline * f.height, 128, f.bytesperline * f.height / 2);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: m2m_encode DEVICE OUTPUT [FOURCC] [frames]\n"); return 2; }
    const char *cc = argc > 3 ? argv[3] : "FWHT";
    int frames = argc > 4 ? atoi(argv[4]) : 30, fd = open(argv[1], O_RDWR);
    FILE *out = fopen(argv[2], "wb");
    if (fd < 0 || !out) { perror("open"); return 1; }
    struct v4l2_capability cap;
    X(fd, VIDIOC_QUERYCAP, &cap);
    if (!(cap.device_caps & V4L2_CAP_VIDEO_M2M)) { fprintf(stderr, "not a single-planar M2M device\n"); return 1; }

    /* BOOK:config */
    /* Names are seen from the application: OUTPUT = what we send, CAPTURE = what we receive. */
    set_format(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE, W, H, v4l2_fourcc(cc[0], cc[1], cc[2], cc[3]));
    struct v4l2_pix_format raw = set_format(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT, W, H,
            V4L2_PIX_FMT_NV12);
    struct v4l2_control gop = {.id = V4L2_CID_MPEG_VIDEO_GOP_SIZE, .value = 10};
    ioctl(fd, VIDIOC_S_CTRL, &gop);                              /* optional control */
    struct queue in = make_queue(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT, V4L2_MEMORY_MMAP, 4);
    struct queue enc = make_queue(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP, 4);
    for (int i = 0; i < enc.n; i++) {
        struct v4l2_buffer b = {.type = enc.type, .memory = enc.memory, .index = i};
        X(fd, VIDIOC_QBUF, &b);
    }
    stream(fd, in.type, 1);
    stream(fd, enc.type, 1);
    /* BOOK:end */

    int sent = 0, got = 0, last = 0;
    long bytes = 0;
    /* BOOK:run */
    while (!last) {
        struct pollfd p = {fd, POLLIN | (sent < frames ? POLLOUT : 0), 0};
        if (sent >= in.n && poll(&p, 1, 2000) <= 0) { fprintf(stderr, "timeout\n"); return 1; }
        if (sent < frames && (sent < in.n || p.revents & POLLOUT)) {
            struct v4l2_buffer b = {.type = in.type, .memory = in.memory, .index = sent};
            if (sent >= in.n)
                X(fd, VIDIOC_DQBUF, &b);                         /* a free raw buffer */
            draw(in.map[b.index], raw, sent);
            b.bytesused = raw.sizeimage;
            b.timestamp.tv_usec = sent * 33333 % 1000000;        /* copied to the packet */
            b.timestamp.tv_sec = sent * 33333 / 1000000;
            X(fd, VIDIOC_QBUF, &b);
            if (++sent == frames) {
                struct v4l2_encoder_cmd stop = {.cmd = V4L2_ENC_CMD_STOP};
                X(fd, VIDIOC_ENCODER_CMD, &stop);  /* drain: finish, then flag LAST */
            }
        }
        if (p.revents & POLLIN) {
            struct v4l2_buffer b = {.type = enc.type, .memory = enc.memory};
            X(fd, VIDIOC_DQBUF, &b);
            fwrite(enc.map[b.index], 1, b.bytesused, out);
            bytes += b.bytesused;
            got += b.bytesused > 0;
            last = !!(b.flags & V4L2_BUF_FLAG_LAST);
            if (!last)
                X(fd, VIDIOC_QBUF, &b);
        }
    }
    /* BOOK:end */
    printf("%s: %d frames in, %d packets out, %ld bytes (raw: %ld)\n", (char *)cap.card, sent, got,
           bytes, (long)raw.sizeimage * sent);
    fclose(out);
    return got != frames;
}
