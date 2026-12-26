/* v4l2.h: small helpers shared by the V4L2 programs of this directory (single-planar API). */
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static inline int xioctl_(int fd, unsigned long req, void *arg, const char *name)
{
    int r;
    do r = ioctl(fd, req, arg); while (r < 0 && errno == EINTR);
    if (r < 0) { fprintf(stderr, "%s: %s\n", name, strerror(errno)); exit(1); }
    return r;
}
#define X(fd, req, arg) xioctl_(fd, req, arg, #req)

struct queue { int fd, type, memory, n; size_t len[8]; unsigned char *map[8]; int dmabuf[8]; };

/* Set the format of one side; returns what the driver accepted. */
static inline struct v4l2_pix_format set_format(int fd, int type, int w, int h, unsigned fourcc)
{
    struct v4l2_format f = {.type = type};
    f.fmt.pix.width = w; f.fmt.pix.height = h;
    f.fmt.pix.pixelformat = fourcc; f.fmt.pix.field = V4L2_FIELD_NONE;
    X(fd, VIDIOC_S_FMT, &f);
    return f.fmt.pix;
}

/* Allocate buffers in the driver (MMAP), or only slots for imported ones (DMABUF). */
static inline struct queue make_queue(int fd, int type, int memory, int n)
{
    struct queue q = {.fd = fd, .type = type, .memory = memory};
    struct v4l2_requestbuffers r = {.count = n, .type = type, .memory = memory};
    X(fd, VIDIOC_REQBUFS, &r);
    q.n = r.count;
    for (int i = 0; i < q.n && memory == V4L2_MEMORY_MMAP; i++) {
        struct v4l2_buffer b = {.type = type, .memory = memory, .index = i};
        X(fd, VIDIOC_QUERYBUF, &b);
        q.len[i] = b.length;
        q.map[i] = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
        q.dmabuf[i] = -1;
    }
    return q;
}

static inline void stream(int fd, int type, int on)
{
    if (on) X(fd, VIDIOC_STREAMON, &type); else X(fd, VIDIOC_STREAMOFF, &type);
}
