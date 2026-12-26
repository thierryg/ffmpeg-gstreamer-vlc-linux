/* udp_ts.c: MPEG-TS over UDP, unicast or multicast, without a framework.
 *   udp_ts send ADDR PORT KBIT/S < file.ts     paced sender, 7 TS packets per datagram
 *   udp_ts recv ADDR PORT [IFACE] > file.ts    receiver; joins the group when ADDR is multicast
 * The receiver stops after 2 s of silence and reports losses to stderr.
 * Build: gcc -O2 -Wall udp_ts.c -o udp_ts */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { TS = 188, DGRAM = 7 * TS };          /* 1316 bytes: fits in an MTU of 1500 */

static void die(const char *what) { perror(what); exit(1); }

/* BOOK:send */
static void sender(struct sockaddr_in *to, int s, double kbps)
{
    unsigned char buf[DGRAM];
    struct timespec t;
    int ttl = 4, dscp = 34 << 2;             /* AF41: interactive video */
    long long step = (long long)(DGRAM * 8 / kbps * 1e6);        /* ns between datagrams */

    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    setsockopt(s, IPPROTO_IP, IP_TOS, &dscp, sizeof dscp);
    clock_gettime(CLOCK_MONOTONIC, &t);
    for (size_t n; (n = fread(buf, 1, sizeof buf, stdin)) > 0;) {
        if (sendto(s, buf, n, 0, (void *)to, sizeof *to) < 0 && errno != ECONNREFUSED)
            die("sendto");
        t.tv_nsec += step;                   /* absolute deadlines: no accumulated drift */
        while (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
    }
}
/* BOOK:end */

/* BOOK:recv */
static void receiver(struct sockaddr_in *on, int s, const char *ifname)
{
    int one = 1, size = 4 << 20;
    socklen_t len = sizeof size;
    unsigned char buf[65536], cbuf[256];
    signed char last[8192];                  /* continuity counter of each PID */
    unsigned long dgrams = 0, cc_err = 0;
    unsigned drops = 0;

    memset(last, -1, sizeof last);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size, sizeof size);    /* limited by rmem_max */
    getsockopt(s, SOL_SOCKET, SO_RCVBUF, &size, &len);
    setsockopt(s, SOL_SOCKET, SO_RXQ_OVFL, &one, sizeof one);    /* the kernel counts drops */
    if (bind(s, (void *)on, sizeof *on))     /* the group address filters other groups */
        die("bind");
    if (IN_MULTICAST(ntohl(on->sin_addr.s_addr))) {
        struct ip_mreqn m = { .imr_multiaddr = on->sin_addr,
                              .imr_ifindex = ifname ? (int)if_nametoindex(ifname) : 0 };
        if (setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m))     /* IGMP report */
            die("IP_ADD_MEMBERSHIP");
    }
    struct pollfd p = { .fd = s, .events = POLLIN };
    while (poll(&p, 1, dgrams ? 2000 : 15000) > 0) {
        struct iovec v = { buf, sizeof buf };
        struct msghdr h = { .msg_iov = &v, .msg_iovlen = 1,
                            .msg_control = cbuf, .msg_controllen = sizeof cbuf };
        ssize_t n = recvmsg(s, &h, 0);
        if (n < 0) die("recvmsg");
        for (struct cmsghdr *c = CMSG_FIRSTHDR(&h); c; c = CMSG_NXTHDR(&h, c))
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SO_RXQ_OVFL)
                memcpy(&drops, CMSG_DATA(c), sizeof drops);
        for (unsigned char *q = buf; q + TS <= buf + n && *q == 0x47; q += TS) {
            int pid = (q[1] & 0x1f) << 8 | q[2], cc = q[3] & 15;
            if (pid != 8191 && q[3] & 0x10) {                    /* has a payload */
                if (last[pid] >= 0 && cc != last[pid] && cc != ((last[pid] + 1) & 15))
                    cc_err++;
                last[pid] = cc;
            }
        }
        dgrams++;
        fwrite(buf, 1, n, stdout);
    }
    fprintf(stderr, "datagrams %lu, continuity errors %lu, dropped by the socket %u, "
            "SO_RCVBUF %d\n", dgrams, cc_err, drops, size);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 4 || (*argv[1] == 's' && argc < 5)) {
        fprintf(stderr, "usage: udp_ts send ADDR PORT KBPS | recv ADDR PORT [IFACE]\n");
        return 2;
    }
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(atoi(argv[3])) };
    if (inet_pton(AF_INET, argv[2], &a.sin_addr) != 1) { fprintf(stderr, "bad address\n"); return 2; }
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (s < 0) die("socket");
    if (*argv[1] == 's') sender(&a, s, atof(argv[4]));
    else receiver(&a, s, argc > 4 ? argv[4] : NULL);
    return 0;
}
