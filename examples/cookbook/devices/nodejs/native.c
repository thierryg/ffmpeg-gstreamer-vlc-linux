/* native.c: the system calls that Node.js does not have, as a small Node-API addon.
 * gcc -std=gnu17 -O2 -Wall -shared -fPIC -I/usr/include/node -o native.node native.c */
#define _GNU_SOURCE
#include <fcntl.h>
#include <node_api.h>
#include <spawn.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#define ARGS(n) napi_value a[n]; size_t argc = n; napi_get_cb_info(e, i, &argc, a, NULL, NULL)

static int64_t num(napi_env e, napi_value v)
{
    int64_t n = 0;
    napi_get_value_int64(e, v, &n);
    return n;
}

static napi_value ret(napi_env e, double n)
{
    napi_value v;
    napi_create_double(e, n, &v);
    return v;
}

static void unmap(napi_env e, void *p, void *size) { (void)e; munmap(p, (size_t)size); }

/* map(fd, size, writable): Buffer on the shared pages, released by the garbage collector */
static napi_value map(napi_env e, napi_callback_info i)
{
    ARGS(3);
    size_t size = (size_t)num(e, a[1]);
    int access = num(e, a[2]) ? PROT_READ | PROT_WRITE : PROT_READ;
    void *p = mmap(NULL, size, access, MAP_SHARED, (int)num(e, a[0]), 0);
    napi_value v;
    if (p == MAP_FAILED || napi_create_external_buffer(e, size, p, unmap, (void *)size, &v))
        return napi_throw_error(e, NULL, "mmap"), NULL;
    return v;
}

// BOOK:native
/* message(socket, buffer, fd): sends the descriptor, or receives one when fd is -1 */
static napi_value message(napi_env e, napi_callback_info i)
{
    ARGS(3);
    union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } c = { 0 };
    struct iovec io;
    int fd = (int)num(e, a[2]), s = (int)num(e, a[0]);
    napi_get_buffer_info(e, a[1], &io.iov_base, &io.iov_len);
    struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = c.b,
                        .msg_controllen = sizeof c };
    if (fd >= 0) {
        c.h = (struct cmsghdr){ CMSG_LEN(sizeof(int)), SOL_SOCKET, SCM_RIGHTS };
        memcpy(CMSG_DATA(&c.h), &fd, sizeof fd);
        return ret(e, sendmsg(s, &m, MSG_NOSIGNAL));
    }
    if (recvmsg(s, &m, MSG_CMSG_CLOEXEC) > 0 && CMSG_FIRSTHDR(&m))
        memcpy(&fd, CMSG_DATA(CMSG_FIRSTHDR(&m)), sizeof fd);
    return ret(e, fd);
}
// BOOK:end

/* memfd(size), seals(fd) */
static napi_value memfd(napi_env e, napi_callback_info i)
{
    ARGS(1);
    int fd = memfd_create("frames", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    return ret(e, ftruncate(fd, num(e, a[0])) ? -1 : fd);
}

static napi_value seal(napi_env e, napi_callback_info i)       /* seal(fd, add): current seals */
{
    ARGS(2);
    int fd = (int)num(e, a[0]);
    if (num(e, a[1]))
        fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_FUTURE_WRITE | F_SEAL_SEAL);
    return ret(e, fcntl(fd, F_GET_SEALS));
}

/* endpoint(path, listen): socket */
static napi_value endpoint(napi_env e, napi_callback_info i)
{
    ARGS(2);
    struct sockaddr_un u = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    napi_get_value_string_utf8(e, a[0], u.sun_path, sizeof u.sun_path, NULL);
    if (num(e, a[1])) {
        unlink(u.sun_path);
        return ret(e, bind(s, (void *)&u, sizeof u) || listen(s, 1) ? -1 : accept(s, NULL, NULL));
    }
    for (int n = 0; n < 200 && connect(s, (void *)&u, sizeof u); n++)
        usleep(20000);
    return ret(e, s);
}

/* transfer(socket, buffer, send) */
static napi_value transfer(napi_env e, napi_callback_info i)
{
    ARGS(3);
    void *p;
    size_t n;
    napi_get_buffer_info(e, a[1], &p, &n);
    int s = (int)num(e, a[0]);
    return ret(e, num(e, a[2]) ? send(s, p, n, MSG_NOSIGNAL) : recv(s, p, n, 0));
}

/* measure(argv): [status, cpu, rss] */
static napi_value measure(napi_env e, napi_callback_info i)
{
    ARGS(1);
    char text[8192], *argv[128];
    uint32_t n, at = 0;
    napi_value v, r;
    napi_get_array_length(e, a[0], &n);
    for (uint32_t k = 0; k < n && k < 127; k++) {
        size_t len;
        napi_get_element(e, a[0], k, &v);
        napi_get_value_string_utf8(e, v, argv[k] = text + at, sizeof text - at, &len);
        at += len + 1;
    }
    argv[n < 127 ? n : 127] = NULL;
    pid_t pid;
    struct rusage u;
    int status = 127 << 8;
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    if (!posix_spawnp(&pid, argv[0], &quiet, NULL, argv, environ))
        wait4(pid, &status, 0, &u);
    else
        memset(&u, 0, sizeof u);
    napi_create_array(e, &r);
    napi_set_element(e, r, 0, ret(e, status));
    napi_set_element(e, r, 1, ret(e, (u.ru_utime.tv_sec + u.ru_stime.tv_sec) * 1e3
                                       + (u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e3));
    napi_set_element(e, r, 2, ret(e, u.ru_maxrss / 1024.0));
    return r;
}

NAPI_MODULE_INIT()
{
    struct { const char *name; napi_callback f; } t[] = {
        { "map", map }, { "message", message }, { "memfd", memfd }, { "seal", seal },
        { "endpoint", endpoint }, { "transfer", transfer }, { "measure", measure } };
    for (size_t k = 0; k < sizeof t / sizeof *t; k++) {
        napi_value f;
        napi_create_function(env, t[k].name, NAPI_AUTO_LENGTH, t[k].f, NULL, &f);
        napi_set_named_property(env, exports, t[k].name, f);
    }
    return exports;
}
