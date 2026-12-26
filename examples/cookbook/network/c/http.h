/* http.h: the smallest HTTP client for the local tests (HTTP/1.0, no TLS, no redirection).
 * Use libcurl in a product. */
#pragma once
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

/* Returns the body, ended with a 0 byte, or NULL. The caller calls free(). body: NULL = GET */
static char *http(const char *url, const char *type, const char *body, size_t *size) {
    char host[128], port[8] = "80", path[1024] = "", head[1600];
    if (sscanf(url, "http://%127[^:/]:%7[0-9]/%1023s", host, port, path) < 2 &&
        sscanf(url, "http://%127[^:/]/%1023s", host, path) < 1)
        return (char *)0;
    struct addrinfo want = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *a;
    if (getaddrinfo(host, port, &want, &a)) return (char *)0;
    int fd = socket(a->ai_family, a->ai_socktype, 0),
        bad = connect(fd, a->ai_addr, a->ai_addrlen);
    freeaddrinfo(a);
    if (bad) return close(fd), (char *)0;
    int n = body
                ? snprintf(head, sizeof head,
                           "POST /%s HTTP/1.0\r\nHost: %s\r\nContent-Type: %s\r\n"
                           "Content-Length: %zu\r\n\r\n",
                           path, host, type, strlen(body))
                : snprintf(head, sizeof head, "GET /%s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
    if (write(fd, head, (size_t)n) != n || (body && write(fd, body, strlen(body)) < 0))
        return close(fd), (char *)0;
    size_t len = 0, cap = 1 << 16;
    char *b = (char *)malloc(cap + 1);
    for (ssize_t k; (k = read(fd, b + len, cap - len)) > 0;)
        if ((len += (size_t)k) == cap) b = (char *)realloc(b, (cap *= 2) + 1);
    close(fd);
    b[len] = 0;
    char *start = strstr(b, "\r\n\r\n");
    if (!start || b[9] != '2') /* "HTTP/1.x 2.." */
        return free(b), (char *)0;
    start += 4;
    *size = len - (size_t)(start - b);
    memmove(b, start, *size + 1);
    return b;
}
