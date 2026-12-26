/* SO_TXTIME: the kernel (qdisc etf) or the network card sends each packet at an exact time.
 *
 *   txtime HOST PORT COUNT PERIOD_US [sleep]      with "sleep": clock_nanosleep() instead
 *   txtime listen PORT COUNT PERIOD_US            measures the spacing with kernel time stamps
 */
#include <arpa/inet.h>
#include <linux/net_tstamp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <time.h>

static int compare(const void *a, const void *b)
{
    int64_t d = *(const int64_t *)a - *(const int64_t *)b;
    return (d > 0) - (d < 0);
}

static int listen_mode(int port, int count, int64_t period)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0), on = 1;
    struct sockaddr_in me = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    struct timeval limit = { .tv_sec = 5 };
    setsockopt(fd, SOL_SOCKET, SO_TIMESTAMPNS, &on, sizeof on);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    if (bind(fd, (struct sockaddr *)&me, sizeof me))
        return perror("bind"), 1;
    int64_t *error = calloc((size_t)count, sizeof *error), last = 0;
    int n = 0;
    for (int i = 0; i < count; i++) {
        char data[64], ctl[128];
        struct iovec io = { data, sizeof data };
        struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = ctl,
                            .msg_controllen = sizeof ctl };
        if (recvmsg(fd, &m, 0) < 0)
            break;
        struct timespec t;
        memcpy(&t, CMSG_DATA(CMSG_FIRSTHDR(&m)), sizeof t);
        int64_t now = t.tv_sec * 1000000000LL + t.tv_nsec;
        if (last)
            error[n++] = llabs(now - last - period);
        last = now;
    }
    if (n < 2)
        return fprintf(stderr, "no packet\n"), 1;
    qsort(error, (size_t)n, sizeof *error, compare);
    printf("%d intervals, error of the spacing: p50 %.1f us, p99 %.1f us, max %.1f us\n", n,
           error[n / 2] / 1e3, error[n * 99 / 100] / 1e3, error[n - 1] / 1e3);
    free(error);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 5)
        return fprintf(stderr, "usage: see the source\n"), 2;
    if (!strcmp(argv[1], "listen"))
        return listen_mode(atoi(argv[2]), atoi(argv[3]), atoll(argv[4]) * 1000);
    int count = atoi(argv[3]), use_sleep = argc > 5;
    int64_t period = atoll(argv[4]) * 1000;
    int fd = socket(AF_INET, SOCK_DGRAM, 0), prio = 3;
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[2])) };
    inet_pton(AF_INET, argv[1], &to.sin_addr);
    /* BOOK:txtime */
    struct sock_txtime cfg = { .clockid = CLOCK_TAI, .flags = SOF_TXTIME_REPORT_ERRORS };
    setsockopt(fd, SOL_SOCKET, SO_PRIORITY, &prio, sizeof prio);     /* selects the queue */
    if (!use_sleep && setsockopt(fd, SOL_SOCKET, SO_TXTIME, &cfg, sizeof cfg))
        return perror("SO_TXTIME"), 1;

    struct timespec t;
    clock_gettime(CLOCK_TAI, &t);
    int64_t due = t.tv_sec * 1000000000LL + t.tv_nsec + 5000000;
    for (int i = 0; i < count; i++, due += period) {
        /* Wake 2 ms before the time with etf, or exactly at the time without it. */
        int64_t wake = use_sleep ? due : due - 2000000;
        struct timespec w = { wake / 1000000000, wake % 1000000000 };
        clock_nanosleep(CLOCK_TAI, TIMER_ABSTIME, &w, NULL);

        char data[64] = { 0 }, ctl[CMSG_SPACE(sizeof(uint64_t))] = { 0 };
        struct iovec io = { data, sizeof data };
        struct msghdr m = { .msg_name = &to, .msg_namelen = sizeof to,
                            .msg_iov = &io, .msg_iovlen = 1 };
        if (!use_sleep) {
            m.msg_control = ctl;
            m.msg_controllen = sizeof ctl;
            struct cmsghdr *c = CMSG_FIRSTHDR(&m);
            c->cmsg_level = SOL_SOCKET;
            c->cmsg_type = SCM_TXTIME;
            c->cmsg_len = CMSG_LEN(sizeof(uint64_t));
            memcpy(CMSG_DATA(c), &due, sizeof due);
        }
        if (sendmsg(fd, &m, 0) < 0)
            return perror("sendmsg"), 1;
    }
    /* BOOK:end */
    return 0;
}
