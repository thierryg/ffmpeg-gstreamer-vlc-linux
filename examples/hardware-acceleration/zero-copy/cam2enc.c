/* cam2enc.c: camera to encoder, with one copy or without copy. V4L2 only.
 *   cam2enc CAMERA ENCODER [zero|copy] [frames] [output file]
 * zero: the buffers of the camera are exported (VIDIOC_EXPBUF) and given to the encoder
 *       (V4L2_MEMORY_DMABUF). The program never touches a pixel.
 * copy: the program copies each frame between two mapped buffers.
 * Tested with vivid (camera) and vicodec (encoder, FWHT codec) in a virtual machine. */
#include "v4l2.h"
#include <poll.h>
#include <time.h>

enum { W = 1280, H = 720, NBUF = 4 };

static double cpu_ms(void)                 /* user + system time of this process */
{
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: cam2enc CAMERA ENCODER [zero|copy] [frames] [file]\n"); return 2; }
    int zero = argc < 4 || strcmp(argv[3], "copy"), frames = argc > 4 ? atoi(argv[4]) : 100;
    int cam = open(argv[1], O_RDWR), enc = open(argv[2], O_RDWR);
    if (cam < 0 || enc < 0) { perror("open"); return 1; }
    FILE *out = argc > 5 ? fopen(argv[5], "wb") : NULL;

    /* BOOK:setup */
    struct v4l2_pix_format c = set_format(cam, V4L2_BUF_TYPE_VIDEO_CAPTURE, W, H,
            V4L2_PIX_FMT_NV12);
    set_format(enc, V4L2_BUF_TYPE_VIDEO_CAPTURE, W, H, V4L2_PIX_FMT_FWHT);  /* encoded side */
    struct v4l2_pix_format e = set_format(enc, V4L2_BUF_TYPE_VIDEO_OUTPUT, W, H,
            V4L2_PIX_FMT_NV12);
    if (c.pixelformat != e.pixelformat || c.bytesperline != e.bytesperline
            || c.height != e.height) {
        fprintf(stderr, "the layouts differ: zero-copy is impossible\n");
        return 1;
    }
    struct queue cq = make_queue(cam, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP, NBUF);
    struct queue rq = make_queue(enc, V4L2_BUF_TYPE_VIDEO_OUTPUT,
                                 zero ? V4L2_MEMORY_DMABUF : V4L2_MEMORY_MMAP, NBUF);
    struct queue bq = make_queue(enc, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP, NBUF);
    for (int i = 0; zero && i < cq.n; i++) {
        struct v4l2_exportbuffer x = {.type = cq.type, .index = i, .flags = O_RDWR | O_CLOEXEC};
        X(cam, VIDIOC_EXPBUF, &x);                     /* buffer i becomes a file descriptor */
        cq.dmabuf[i] = x.fd;
    }
    /* BOOK:end */
    for (int i = 0; i < cq.n; i++) {
        struct v4l2_buffer b = {.type = cq.type, .memory = cq.memory, .index = i};
        X(cam, VIDIOC_QBUF, &b);
    }
    for (int i = 0; i < bq.n; i++) {
        struct v4l2_buffer b = {.type = bq.type, .memory = bq.memory, .index = i};
        X(enc, VIDIOC_QBUF, &b);
    }
    stream(cam, cq.type, 1); stream(enc, rq.type, 1); stream(enc, bq.type, 1);

    long bytes = 0;
    int done = 0, sent = 0;
    double copying = 0;
    /* BOOK:loop */
    while (done < frames) {
        struct pollfd p[2] = {{cam, POLLIN, 0}, {enc, POLLIN | POLLOUT, 0}};
        if (poll(p, 2, 2000) <= 0) { fprintf(stderr, "timeout\n"); return 1; }
        if (p[0].revents & POLLIN && sent < frames) {
            struct v4l2_buffer b = {.type = cq.type, .memory = cq.memory};
            X(cam, VIDIOC_DQBUF, &b);  /* the camera gives a frame */
            struct v4l2_buffer o = {.type = rq.type, .memory = rq.memory, .index = b.index,
                                    .bytesused = b.bytesused, .length = c.sizeimage,
                                    .timestamp = b.timestamp};
            if (zero) {
                o.m.fd = cq.dmabuf[b.index];                           /* the same memory */
            } else {
                double t0 = cpu_ms();
                memcpy(rq.map[b.index], cq.map[b.index], b.bytesused);
                copying += cpu_ms() - t0;
                X(cam, VIDIOC_QBUF, &b);  /* already copied: give back */
            }
            X(enc, VIDIOC_QBUF, &o);
            sent++;
        }
        if (p[1].revents & POLLOUT) {
            struct v4l2_buffer o = {.type = rq.type, .memory = rq.memory};
            if (ioctl(enc, VIDIOC_DQBUF, &o) == 0 && zero) {  /* the encoder has finished */
                struct v4l2_buffer b = {.type = cq.type, .memory = cq.memory, .index = o.index};
                X(cam, VIDIOC_QBUF, &b);  /* only now: back to the camera */
            }
        }
        if (p[1].revents & POLLIN) {
            struct v4l2_buffer b = {.type = bq.type, .memory = bq.memory};
            X(enc, VIDIOC_DQBUF, &b);
            if (b.flags & V4L2_BUF_FLAG_ERROR) { fprintf(stderr, "encoding error\n"); return 1; }
            bytes += b.bytesused; done++;
            if (out) fwrite(bq.map[b.index], 1, b.bytesused, out);
            X(enc, VIDIOC_QBUF, &b);
        }
    }
    /* BOOK:end */
    printf("%s: %d frames %dx%d, %ld bytes encoded, CPU spent on copies: %.3f ms per frame\n", zero ? "zero-copy" : "copy",
           done, W, H, bytes, copying / done);
    stream(cam, cq.type, 0); stream(enc, rq.type, 0); stream(enc, bq.type, 0);
    if (out) fclose(out);
    return 0;
}
