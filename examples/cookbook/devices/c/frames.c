/* frames.c: video frames in a sealed memfd, passed through a Unix socket. 1920x1080 I420.
 * frames send SOCKET COUNT FPS (0 = maximum)  |  frames recv SOCKET
 * gcc -std=gnu17 -O2 -Wall -o frames frames.c */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

struct hello { char magic[4]; uint32_t w, h, slots, size; };        /* + 1 descriptor */
struct ready { uint32_t slot, seq; uint64_t t; };                   /* answer: uint32_t slot */
enum { W = 1920, H = 1080, SLOTS = 4, SIZE = W * H * 3 / 2 };

static uint64_t now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000ull + t.tv_nsec;
}

static int cmp(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

// BOOK:frames
/* One message with an optional descriptor in the ancillary data. */
static ssize_t message(int s, void *data, size_t n, int *fd, int sending)
{
    union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } c = { 0 };
    struct iovec io = { data, n };
    struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = c.b,
                        .msg_controllen = sizeof c.b };
    if (sending) {
        c.h = (struct cmsghdr){ CMSG_LEN(sizeof(int)), SOL_SOCKET, SCM_RIGHTS };
        memcpy(CMSG_DATA(&c.h), fd, sizeof(int));
        return sendmsg(s, &m, MSG_NOSIGNAL);
    }
    ssize_t r = recvmsg(s, &m, MSG_CMSG_CLOEXEC);
    struct cmsghdr *h = CMSG_FIRSTHDR(&m);
    *fd = -1;
    if (h && h->cmsg_type == SCM_RIGHTS)
        memcpy(fd, CMSG_DATA(h), sizeof(int));          /* a new number, the same file */
    return r;
}

static uint8_t *create(int *fd)
{
    *fd = memfd_create("frames", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (*fd < 0 || ftruncate(*fd, SLOTS * SIZE))
        return MAP_FAILED;
    uint8_t *p = mmap(NULL, SLOTS * SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, *fd, 0);
    /* Nobody can change the size, and the receiver cannot write. Our mapping stays valid. */
    fcntl(*fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_FUTURE_WRITE | F_SEAL_SEAL);
    return p;
}
// BOOK:end

static int sender(int s, uint32_t count, int fps)
{
    int fd;
    uint8_t *p = create(&fd);
    struct hello h = { "FRM1", W, H, SLOTS, SIZE };
    if (p == MAP_FAILED || message(s, &h, sizeof h, &fd, 1) < 0)
        return perror("sender"), 1;
    uint64_t start = now();
    for (uint32_t q = 0; q < count; q++) {
        uint32_t back;
        if (q >= SLOTS && recv(s, &back, sizeof back, 0) != sizeof back)      /* free slot */
            return 1;
        if (fps) {
            uint64_t t = start + q * 1000000000ull / fps;
            struct timespec w = { t / 1000000000, t % 1000000000 };
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &w, NULL);
        }
        memset(p + (size_t)(q % SLOTS) * SIZE, q & 255, SIZE);                /* the "camera" */
        struct ready r = { q % SLOTS, q, now() };
        if (send(s, &r, sizeof r, MSG_NOSIGNAL) < 0)
            return 1;
    }
    /* Read the last answers: close() with unread data gives ECONNRESET to the receiver. */
    for (uint32_t back, n = count < SLOTS ? count : SLOTS;
         n && recv(s, &back, 4, 0) == 4; n--) { }
    return 0;
}

static int receiver(int s)
{
    int fd, errors = 0, n = 0;
    struct hello h;
    if (message(s, &h, sizeof h, &fd, 0) != sizeof h || fd < 0 || memcmp(h.magic, "FRM1", 4)
        || !(fcntl(fd, F_GET_SEALS) & F_SEAL_SHRINK)             /* else: SIGBUS is possible */
        || lseek(fd, 0, SEEK_END) < (off_t)h.slots * h.size)
        return fprintf(stderr, "bad hello\n"), 1;
    const uint8_t *p = mmap(NULL, (size_t)h.slots * h.size, PROT_READ, MAP_SHARED, fd, 0);
    static uint64_t late[100000];
    uint64_t first = 0, last = 0;
    struct ready r;
    while (recv(s, &r, sizeof r, 0) == sizeof r && r.slot < h.slots && n < 100000) {
        last = now();
        first = n ? first : last;
        late[n++] = last - r.t;
        const uint8_t *f = p + (size_t)r.slot * h.size;
        for (uint32_t i = 0; i < h.size; i += 4096)
            errors += f[i] != (r.seq & 255);
        send(s, &r.slot, sizeof r.slot, MSG_NOSIGNAL);           /* the slot is free again */
    }
    qsort(late, n, sizeof *late, cmp);
    printf("{\"frames\":%d,\"errors\":%d,\"p50_us\":%.0f,\"p95_us\":%.0f,\"fps\":%.0f}\n",
           n, errors,
           late[n / 2] / 1e3, late[n * 95 / 100] / 1e3, (n - 1) * 1e9 / (last - first + 1));
    return errors != 0;
}

int main(int argc, char **argv)
{
    int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0), tries = 200;
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if (argc < 3)
        return 2;
    snprintf(a.sun_path, sizeof a.sun_path, "%s", argv[2]);
    if (!strcmp(argv[1], "send")) {
        unlink(a.sun_path);
        if (bind(s, (void *)&a, sizeof a) || listen(s, 1))
            return perror("bind"), 1;
        return sender(accept(s, NULL, NULL), atoi(argv[3]), atoi(argv[4]));
    }
    while (connect(s, (void *)&a, sizeof a) && tries--)
        usleep(20000);
    return receiver(s);
}
