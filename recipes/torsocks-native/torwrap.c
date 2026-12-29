/* Native wasm32 "torsocks": link into a program with the flags in torsocks-ldflags.
 * TCP goes through SOCKS5 at 127.0.0.1:9050; names are resolved by the proxy; other traffic is refused.
 * Loopback and AF_UNIX are left alone. */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int __real_connect(int, const struct sockaddr *, socklen_t);
ssize_t __real_sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
ssize_t __real_sendmsg(int, const struct msghdr *, int);
int __real_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);

/* a name is handed to the program as a placeholder 240.0.x.y, and swapped back at connect() */
static char *names[1024]; static int nnames;

/* a host program may override this to switch Tor on and off */
__attribute__((weak)) int torwrap_enabled(void) { return 1; }
/* placeholder table, for programs that answer DNS themselves or hand it to a child */
int torwrap_name(const char *host) {
    for (int i = 0; i < nnames; i++) if (!strcmp(names[i], host)) return i;
    if (nnames == 1024 || strlen(host) > 255 || !(names[nnames] = strdup(host))) return -1;
    return nnames++;
}
char **torwrap_names(int *n) { *n = nnames; return names; }
static int local(const struct sockaddr *a) {
    if (!torwrap_enabled()) return 1;
    if (!a || a->sa_family == AF_UNIX || a->sa_family == AF_UNSPEC || a->sa_family == 16 /* netlink */) return 1;
    if (a->sa_family == AF_INET) return (ntohl(((const struct sockaddr_in *)a)->sin_addr.s_addr) >> 24) == 127;
    if (a->sa_family == AF_INET6) return IN6_IS_ADDR_LOOPBACK(&((const struct sockaddr_in6 *)a)->sin6_addr);
    return 0;
}
static int xfer(int fd, void *buf, size_t n, int wr) {
    char *p = buf;
    while (n) { ssize_t r = wr ? write(fd, p, n) : read(fd, p, n); if (r <= 0) { if (r < 0 && errno == EINTR) continue; return -1; } p += r; n -= r; }
    return 0;
}
static int socks(int fd, const struct sockaddr *a) {
    struct sockaddr_in p = {.sin_family = AF_INET, .sin_port = htons(9050), .sin_addr.s_addr = htonl(0x7f000001)};
    unsigned char m[300] = {5, 1, 0}; int n = 4;
    const struct sockaddr_in *v4 = (const void *)a; const struct sockaddr_in6 *v6 = (const void *)a;
    if (a->sa_family == AF_INET6) return errno = ENETUNREACH, -1;   /* an AF_INET6 socket cannot reach the IPv4 proxy */
    if (a->sa_family != AF_INET) return errno = EAFNOSUPPORT, -1;
    (void)v6;
    if (__real_connect(fd, (void *)&p, sizeof p)) return -1;
    if (xfer(fd, m, 3, 1) || xfer(fd, m, 2, 0) || m[0] != 5 || m[1]) return errno = ECONNREFUSED, -1;
    memcpy(m, "\5\1\0", 3);
    uint32_t ip = ntohl(v4->sin_addr.s_addr);
    if ((ip >> 16) == 0xf000 && (int)(ip & 0xffff) < nnames) {
        const char *h = names[ip & 0xffff]; size_t l = strlen(h);
        m[3] = 3; m[4] = l; memcpy(m + 5, h, l); n = 5 + l;
    } else { m[3] = 1; memcpy(m + 4, &v4->sin_addr, 4); n = 8; }
    memcpy(m + n, &v4->sin_port, 2); n += 2;
    if (xfer(fd, m, n, 1) || xfer(fd, m, 4, 0) || m[1]) return errno = ECONNREFUSED, -1;
    int rest = m[3] == 1 ? 6 : m[3] == 4 ? 18 : -1;
    if (rest < 0 || xfer(fd, m + 4, rest, 0)) return errno = ECONNREFUSED, -1;
    return 0;
}
int __wrap_connect(int fd, const struct sockaddr *a, socklen_t len) {
    if (local(a)) return __real_connect(fd, a, len);
    int type = 0; socklen_t tl = sizeof type;
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &tl) || type != SOCK_STREAM) return errno = EPERM, -1;
    int fl = fcntl(fd, F_GETFL); if (fl >= 0) fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
    int r = socks(fd, a), e = errno;
    if (fl >= 0) fcntl(fd, F_SETFL, fl);
    errno = e; return r;
}
ssize_t __wrap_sendto(int fd, const void *b, size_t n, int f, const struct sockaddr *a, socklen_t l) {
    if (a && !local(a)) return errno = EPERM, -1;
    return __real_sendto(fd, b, n, f, a, l);
}
ssize_t __wrap_sendmsg(int fd, const struct msghdr *m, int f) {
    if (m && m->msg_name && !local(m->msg_name)) return errno = EPERM, -1;
    return __real_sendmsg(fd, m, f);
}
int __wrap_getaddrinfo(const char *host, const char *svc, const struct addrinfo *hints, struct addrinfo **res) {
    struct in_addr a4; struct in6_addr a6;
    if (!torwrap_enabled() || !host || !strcmp(host, "localhost") || inet_pton(AF_INET, host, &a4) == 1 || inet_pton(AF_INET6, host, &a6) == 1)
        return __real_getaddrinfo(host, svc, hints, res);
    if (hints && hints->ai_family == AF_INET6) return EAI_NONAME;
    if (nnames == 1024 || strlen(host) > 255) return EAI_FAIL;
    char fake[16]; snprintf(fake, sizeof fake, "240.0.%d.%d", nnames >> 8, nnames & 255);
    if (!(names[nnames] = strdup(host))) return EAI_MEMORY;
    nnames++;
    struct addrinfo h = hints ? *hints : (struct addrinfo){0};
    h.ai_family = AF_INET; h.ai_flags = (h.ai_flags & ~AI_ADDRCONFIG) | AI_NUMERICHOST;
    return __real_getaddrinfo(fake, svc, &h, res);
}
/* the older resolver calls would send DNS outside Tor */
struct hostent *__wrap_gethostbyname(const char *h) { (void)h; h_errno = NO_RECOVERY; return 0; }
struct hostent *__wrap_gethostbyname2(const char *h, int f) { (void)h; (void)f; h_errno = NO_RECOVERY; return 0; }
int __wrap_res_query(const char *n, int c, int t, unsigned char *a, int l) { (void)n; (void)c; (void)t; (void)a; (void)l; errno = EPERM; return -1; }
int __wrap_res_send(const unsigned char *m, int n, unsigned char *a, int l) { (void)m; (void)n; (void)a; (void)l; errno = EPERM; return -1; }
