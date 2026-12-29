/* aarch64 syscall numbers and struct layouts -> host libc calls */
#define RET(x) ({ long r_ = (x); r_ < 0 ? -errno : r_; })
/* aarch64 and the host (asm-generic) disagree on four open flags */
static int oflags_g2h(int f) { int o = f & ~(040000 | 0100000 | 0200000 | 0400000); if (f & 040000) o |= O_DIRECTORY; if (f & 0100000) o |= O_NOFOLLOW; return o; }
static int oflags_h2g(int f) { int o = f & ~(O_DIRECTORY | O_NOFOLLOW | 0100000); if (f & O_DIRECTORY) o |= 040000; if (f & O_NOFOLLOW) o |= 0100000; return o; }
struct gstat { uint64_t dev, ino; uint32_t mode, nlink, uid, gid; uint64_t rdev, pad1; int64_t size; int32_t blksize, pad2; int64_t blocks, at, atn, mt, mtn, ct, ctn; uint32_t u[2]; };
static long put_stat(uint64_t g, struct stat *s) {
    struct gstat o = {.dev = s->st_dev, .ino = s->st_ino, .mode = s->st_mode, .nlink = s->st_nlink, .uid = s->st_uid, .gid = s->st_gid,
        .rdev = s->st_rdev, .size = s->st_size, .blksize = s->st_blksize, .blocks = s->st_blocks, .at = s->st_atim.tv_sec, .atn = s->st_atim.tv_nsec,
        .mt = s->st_mtim.tv_sec, .mtn = s->st_mtim.tv_nsec, .ct = s->st_ctim.tv_sec, .ctn = s->st_ctim.tv_nsec};
    return TO(g, &o, sizeof o);
}
static long put_ts(uint64_t g, struct timespec *t) { int64_t v[2] = {t->tv_sec, t->tv_nsec}; return TO(g, v, 16); }
static struct timespec get_ts(uint64_t g) { return (struct timespec){.tv_sec = get64(g), .tv_nsec = get64(g + 8)}; }
static long rw(int fd, uint64_t buf, size_t n, int wr, long long off) {
    static char tmp[65536]; if (n > sizeof tmp) n = sizeof tmp;
    if (wr) { if (FROM(tmp, buf, n)) return -EFAULT; return RET(off < 0 ? write(fd, tmp, n) : pwrite(fd, tmp, n, off)); }
    if (n && !fault_in(buf, 1)) return -EFAULT;
    long r = RET(off < 0 ? read(fd, tmp, n) : pread(fd, tmp, n, off));
    if (r > 0 && TO(buf, tmp, r)) return -EFAULT;
    return r;
}
static long long do_mmap(uint64_t addr, uint64_t len, int prot, int flags, int fd, uint64_t off) {
    if (!len) return -EINVAL;
    len = (len + PG - 1) & ~(PG - 1);
    if (flags & 0x10) { if (addr & (PG - 1)) return -EINVAL; unmap(addr, addr + len); }   /* MAP_FIXED */
    else { addr = mmap_next; mmap_next += len + PG; }
    if (flags & 0x20) { add_vma(addr, addr + len, prot); return addr; }                    /* anonymous: paged in on demand */
    if ((flags & 1) && (prot & 2)) return -ENODEV;                                         /* writable MAP_SHARED */
    add_vma(addr, addr + len, 3);
    char buf[4096];
    for (uint64_t o = 0; o < len; o += PG) { ssize_t n = pread(fd, buf, PG, off + o); if (n <= 0) break; if (TO(addr + o, buf, n)) return -ENOMEM; }
    carve(addr, addr + len, prot); walk(root, 3, 0, addr, addr + len, prot_leaf, &prot); kw_flush_tlb_all(cpu);
    return addr;
}
static char **gvec(uint64_t g) {
    int n = 0; if (g) while (get64(g + 8 * n)) n++;
    char **v = calloc(n + 1, sizeof *v); for (int i = 0; i < n; i++) v[i] = gstr(get64(g + 8 * i));
    return v;
}
/* ---- blocking without stopping the other threads ---- */
static void park(int state) { thr[cur].state = state; resched = 1; }
/* re-execute the svc later: when fd is ready, or at `wake` */
static void retry(int fd, short ev, int64_t wake) { regs.pc -= 4; thr[cur].fd = fd; thr[cur].ev = ev; thr[cur].wake = wake; park(T_RETRY); }
static int would_block(int fd, short ev) {
    if (nthr < 2) return 0;
    int fl = fcntl(fd, F_GETFL); struct pollfd q = {fd, ev, 0};
    if (fl < 0 || (fl & O_NONBLOCK) || poll(&q, 1, 0) != 0) return 0;
    retry(fd, ev, -1); return 1;
}
static int futex_wake(uint64_t addr, int n, uint32_t bits) {
    int woke = 0;
    for (int i = 0; i < MAXTHR && woke < n; i++)
        if (thr[i].state == T_FUTEX && thr[i].futex == addr && (thr[i].bits & bits)) { thr[i].state = T_RUN; thr[i].regs.x[0] = 0; thr[i].deadline = 0; woke++; }
    return woke;
}
static void thread_exit(int code) {
    if (thr[cur].cleartid) { uint32_t z = 0; TO(thr[cur].cleartid, &z, 4); futex_wake(thr[cur].cleartid, 1, -1); }
    thr[cur].state = T_FREE; if (--nthr == 0) _exit(code); resched = 1;
}
static long long new_thread(uint64_t *x) {
    uint64_t flags = x[0]; int i = 0; while (i < MAXTHR && thr[i].state != T_FREE) i++;
    if (i == MAXTHR) return -EAGAIN;
    struct thr *t = &thr[i]; memset(t, 0, sizeof *t); t->regs = regs; t->regs.x[0] = 0; if (x[1]) t->regs.sp = x[1];
    if (flags & 0x80000) t->regs.tpidr_el0 = x[3];
    t->tid = 0x200000 + ++tidseq; t->state = T_RUN; nthr++;
    uint32_t v = t->tid; if (flags & 0x00100000) TO(x[2], &v, 4); if (flags & 0x01000000) TO(x[4], &v, 4); if (flags & 0x00200000) t->cleartid = x[4];
    return t->tid;
}
/* ---- DNS without UDP: queries to port 53 are answered here with Tor placeholders ---- */
static int dnspeer[256]; static struct sockaddr_in dnsfrom[256];
static void dns_close(int fd) { if (fd >= 0 && fd < 256 && dnspeer[fd]) { close(dnspeer[fd]); dnspeer[fd] = 0; } }
static int dns_attach(int fd, const void *sa) {
    const struct sockaddr_in *a = sa; int type = 0; socklen_t l = sizeof type;
    if (!tor || fd < 0 || fd >= 256) return 0;
    if (dnspeer[fd]) return 1;
    if ((a->sin_family != AF_INET && a->sin_family != AF_INET6) || a->sin_port != htons(53)) return 0;
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &l) || type != SOCK_DGRAM || a->sin_family != AF_INET) return 0;
    int p[2], fl = fcntl(fd, F_GETFL); if (socketpair(AF_UNIX, SOCK_DGRAM, 0, p)) return 0;
    int hi = fcntl(p[1], F_DUPFD_CLOEXEC, 200); close(p[1]); dup2(p[0], fd); close(p[0]); fcntl(fd, F_SETFL, fl);
    dnspeer[fd] = hi; dnsfrom[fd] = *a; return 1;
}
static long dns_query(int fd, const unsigned char *q, size_t n) {
    unsigned char r[600]; char host[256]; size_t i = 12, h = 0;
    if (n < 17 || n > 512) return -EINVAL;
    while (i < n && q[i]) { unsigned l = q[i++]; if (l > 63 || i + l > n || h + l + 1 > 254) return -EINVAL; if (h) host[h++] = '.'; memcpy(host + h, q + i, l); h += l; i += l; }
    host[h] = 0; if (i + 5 > n) return -EINVAL;
    size_t qend = i + 5; int type = q[i + 1] << 8 | q[i + 2], idx = type == 1 ? torwrap_name(host) : -1;
    memcpy(r, q, qend); r[2] = 0x81; r[3] = 0x80; r[4] = 0; r[5] = 1; memset(r + 6, 0, 6);
    if (idx >= 0) { unsigned char an[16] = {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 1, 0, 4, 240, 0, idx >> 8, idx & 255}; r[7] = 1; memcpy(r + qend, an, 16); qend += 16; }
    return write(dnspeer[fd], r, qend) < 0 ? -errno : (long)n;
}
static long sock_send(int fd, const void *d, size_t n, int fl, const void *sa, uint32_t sl) {
    if (sa) dns_attach(fd, sa);
    if (tor && fd >= 0 && fd < 256 && dnspeer[fd]) return dns_query(fd, d, n);
    long r = sendto(fd, d, n, fl, sa, sl); return r < 0 ? -errno : r;
}
static long sock_recv(int fd, void *d, size_t n, int fl, void *sa, socklen_t *sl) {
    long r = recvfrom(fd, d, n, fl, sa, sl); if (r < 0) return -errno;
    if (tor && fd < 256 && dnspeer[fd] && sa) { memcpy(sa, &dnsfrom[fd], sizeof dnsfrom[fd]); *sl = sizeof dnsfrom[fd]; }
    return r;
}
/* one guest msghdr: gather/scatter through a host buffer (no control messages) */
static long long do_msg(int fd, uint64_t m, int flags, int send) {
    static char d[65536]; char sa[128] = {0};
    uint64_t name = get64(m), iov = get64(m + 16), niov = get64(m + 24); uint32_t namelen = get64(m + 8);
    if (send) {
        size_t n = 0;
        for (uint64_t i = 0; i < niov; i++) { uint64_t b = get64(iov + 16 * i), l = get64(iov + 16 * i + 8); if (l > sizeof d - n) l = sizeof d - n; if (FROM(d + n, b, l)) return -EFAULT; n += l; }
        if (name) FROM(sa, name, namelen < 128 ? namelen : 128);
        return sock_send(fd, d, n, flags, name ? sa : 0, name ? namelen : 0);
    }
    socklen_t sl = sizeof sa; long r = sock_recv(fd, d, sizeof d, flags, sa, &sl); if (r < 0) return r;
    long done = 0;
    for (uint64_t i = 0; i < niov && done < r; i++) { uint64_t b = get64(iov + 16 * i), l = get64(iov + 16 * i + 8); if (l > (uint64_t)(r - done)) l = r - done; if (TO(b, d + done, l)) return -EFAULT; done += l; }
    if (name) { TO(name, sa, namelen < sl ? namelen : sl); TO(m + 8, &sl, 4); }
    uint64_t zero = 0; TO(m + 40, &zero, 8); uint32_t mf = 0; TO(m + 48, &mf, 4);
    return done;
}
static void push_sigchld(void);
static void syscall_dispatch(void) {
    uint64_t *x = regs.x; long nr = x[8]; long long r = -ENOSYS;   /* 64-bit: long is 32-bit here */
    int a0 = x[0], a1 = x[1];
    char b1[4096], b2[4096]; struct stat st; struct timespec ts;
#define PATH(var, reg, buf) char *var##_s = gstr(x[reg]); if (!var##_s) { r = -EFAULT; break; } const char *var = rpath(var##_s, buf)
#define DIRFD(v) ((int)(v) == -100 ? AT_FDCWD : (int)(v))
    switch (nr) {
    case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15: case 16: r = -EOPNOTSUPP; break;   /* xattr */
    case 17: { char c[4096]; if (!getcwd(c, sizeof c)) r = -errno; else if (strlen(c) + 1 > x[1]) r = -ERANGE; else { r = strlen(c) + 1; TO(x[0], c, r); } break; }
    case 19: r = RET(eventfd(x[0], oflags_g2h(x[1]))); break;
    case 20: r = RET(epoll_create1(oflags_g2h(x[0]))); break;
    case 21: { struct { uint32_t ev, pad; uint64_t data; } g = {0}; if (x[3] && FROM(&g, x[3], 16)) { r = -EFAULT; break; }
               struct epoll_event e = {.events = g.ev, .data.u64 = g.data}; r = RET(epoll_ctl(a0, a1, x[2], x[3] ? &e : 0)); break; }
    case 22: { struct epoll_event e[64]; int max = x[2] < 64 ? x[2] : 64, ms = x[3];
               r = RET(epoll_wait(a0, e, max, nthr > 1 ? 0 : ms));
               if (nthr > 1) { int64_t now = now_ns(), dl = thr[cur].deadline ? thr[cur].deadline : ms < 0 ? -1 : now + ms * 1000000LL;
                   if (r == 0 && (dl < 0 || now < dl)) { thr[cur].deadline = dl; retry(a0, POLLIN, dl); return; }
                   thr[cur].deadline = 0; }
               for (long long i = 0; i < r; i++) { struct { uint32_t ev, pad; uint64_t data; } g = {e[i].events, 0, e[i].data.u64}; TO(x[1] + 16 * i, &g, 16); } break; }
    case 23: r = RET(dup(a0)); break;
    case 24: r = RET(dup3(a0, a1, oflags_g2h(x[2]))); break;
    case 25: r = a1 == 0 || a1 == 1030 || a1 == 1 || a1 == 2 || a1 == 3 || a1 == 4 ? RET(fcntl(a0, a1, a1 == 4 ? oflags_g2h(x[2]) : (int)x[2])) : -EINVAL;
             if (a1 == 3 && r >= 0) r = oflags_h2g(r); break;
    case 29: { char io[64] = {0}; unsigned c = x[1];
               if (c == 0x5421) { int on = 0; FROM(&on, x[2], 4); int fl = fcntl(a0, F_GETFL); r = fl < 0 ? -errno : RET(fcntl(a0, F_SETFL, on ? fl | O_NONBLOCK : fl & ~O_NONBLOCK)); break; }   /* FIONBIO */
               if (c == 0x5450 || c == 0x5451) { r = RET(fcntl(a0, F_SETFD, c == 0x5451 ? FD_CLOEXEC : 0)); break; } int sz = c == 0x5413 ? 8 : c >= 0x5401 && c <= 0x5404 ? 36 : c == 0x540f || c == 0x5410 || c == 0x541b ? 4 : -1;
               if (sz < 0) { r = -ENOTTY; break; }
               if ((c >= 0x5402 && c <= 0x5404) || c == 0x5410) FROM(io, x[2], sz);
               r = RET(ioctl(a0, c, io)); if (!r && (c == 0x5401 || c == 0x5413 || c == 0x540f || c == 0x541b)) TO(x[2], io, sz); break; }
    case 32: r = RET(syscall(SYS_flock, a0, a1)); break;
    case 34: { PATH(p, 1, b1); r = RET(mkdirat(DIRFD(a0), p, x[2])); break; }
    case 35: { PATH(p, 1, b1); r = RET(unlinkat(DIRFD(a0), p, x[2])); break; }
    case 36: { char *t = gstr(x[0]); PATH(p, 2, b1); r = RET(symlinkat(t, DIRFD(a1), p)); break; }
    case 37: { PATH(o, 1, b1); PATH(n, 3, b2); r = RET(linkat(DIRFD(a0), o, DIRFD(x[2]), n, x[4])); break; }
    case 38: case 276: { PATH(o, 1, b1); PATH(n, 3, b2); r = nr == 276 && x[4] ? -EINVAL : RET(renameat(DIRFD(a0), o, DIRFD(x[2]), n)); break; }
    case 46: r = RET(ftruncate(a0, x[1])); break;
    case 48: case 439: { PATH(p, 1, b1); r = RET(faccessat(DIRFD(a0), p, x[2], 0)); break; }
    case 49: { PATH(p, 0, b1); r = RET(chdir(p)); break; }
    case 50: r = RET(fchdir(a0)); break;
    case 52: r = RET(fchmod(a0, a1)); break;
    case 53: { PATH(p, 1, b1); r = RET(fchmodat(DIRFD(a0), p, x[2], 0)); break; }
    case 54: { PATH(p, 1, b1); r = RET(fchownat(DIRFD(a0), p, x[2], x[3], x[4])); break; }
    case 55: r = RET(fchown(a0, a1, x[2])); break;
    case 56: { PATH(p, 1, b1); r = RET(openat(DIRFD(a0), p, oflags_g2h(x[2]), (int)x[3])); break; }
    case 57: dns_close(a0); r = RET(close(a0)); break;
    case 59: { int p[2]; r = RET(pipe2(p, oflags_g2h(x[1]))); if (!r) TO(x[0], p, 8); break; }
    case 61: { static char d[32768]; size_t n = x[2] < sizeof d ? x[2] : sizeof d; r = RET(syscall(SYS_getdents64, a0, d, n)); if (r > 0) TO(x[1], d, r); break; }
    case 62: { off_t o = lseek(a0, (int64_t)x[1], x[2]); r = o < 0 ? -errno : o; break; }
    case 63: if (would_block(a0, POLLIN)) return; r = rw(a0, x[1], x[2], 0, -1); break;
    case 64: if (would_block(a0, POLLOUT)) return; r = rw(a0, x[1], x[2], 1, -1); break;
    case 65: case 66: { if (would_block(a0, nr == 66 ? POLLOUT : POLLIN)) return; long tot = 0; r = 0;
        for (uint64_t i = 0; i < x[2]; i++) { uint64_t b = get64(x[1] + 16 * i), n = get64(x[1] + 16 * i + 8); if (!n) continue;
            long c = rw(a0, b, n, nr == 66, -1); if (c < 0) { r = c; break; } tot += c; if ((uint64_t)c < n) break; }
        if (tot) r = tot; break; }
    case 67: r = rw(a0, x[1], x[2], 0, x[3]); break;
    case 68: r = rw(a0, x[1], x[2], 1, x[3]); break;
    case 71: { static char d[65536]; size_t left = x[3] < 0x7ffff000 ? x[3] : 0x7ffff000; long tot = 0; off_t off = x[2] ? (off_t)get64(x[2]) : 0; r = 0;
        while (left) { size_t c = left < sizeof d ? left : sizeof d; ssize_t n = x[2] ? pread(a1, d, c, off) : read(a1, d, c);
            if (n <= 0) { if (n < 0) r = -errno; break; }
            ssize_t done = 0; while (done < n) { ssize_t w = write(a0, d + done, n - done); if (w <= 0) break; done += w; }
            off += done; tot += done; left -= done; if (done < n) { r = -errno; break; } if (n < (ssize_t)c) break; }
        if (x[2]) { int64_t o = off; TO(x[2], &o, 8); } if (tot) r = tot; break; }
    case 72: case 73: {                                            /* pselect6 / ppoll */
        struct pollfd pf[256]; int n = 0; uint64_t set[3][4] = {{0}};
        if (nr == 73) { n = x[1] < 256 ? x[1] : 256; FROM(pf, x[0], n * 8); }
        else { int nfds = a0 < 256 ? a0 : 256; for (int k = 0; k < 3; k++) if (x[1 + k]) FROM(set[k], x[1 + k], (nfds + 63) / 64 * 8);
               for (int fd = 0; fd < nfds; fd++) { short ev = 0; if (set[0][fd/64] >> (fd%64) & 1) ev |= POLLIN; if (set[1][fd/64] >> (fd%64) & 1) ev |= POLLOUT; if (ev) pf[n++] = (struct pollfd){fd, ev, 0}; } }
        uint64_t tp = nr == 73 ? x[2] : x[4]; int ms = -1; if (tp) { ts = get_ts(tp); ms = ts.tv_sec * 1000 + ts.tv_nsec / 1000000; }
        if (nthr > 1) {
            int64_t dl = thr[cur].deadline ? thr[cur].deadline : ms < 0 ? -1 : now_ns() + ms * 1000000LL, now = now_ns();
            r = RET(poll(pf, n, 0));
            if (r == 0 && (dl < 0 || now < dl)) { thr[cur].deadline = dl; int64_t w = now + 2000000; retry(-1, 0, dl >= 0 && dl < w ? dl : w); return; }
            thr[cur].deadline = 0;
        } else r = RET(poll(pf, n, ms));
        if (r < 0) break;
        if (nr == 73) TO(x[0], pf, n * 8);
        else { uint64_t out[2][4] = {{0}}; int c = 0;
               for (int i = 0; i < n; i++) { int fd = pf[i].fd;
                   if (pf[i].events & POLLIN && pf[i].revents & (POLLIN | POLLHUP | POLLERR)) out[0][fd/64] |= 1ULL << (fd%64), c++;
                   if (pf[i].events & POLLOUT && pf[i].revents & (POLLOUT | POLLERR)) out[1][fd/64] |= 1ULL << (fd%64), c++; }
               int nfds = a0 < 256 ? a0 : 256; for (int k = 0; k < 2; k++) if (x[1 + k]) TO(x[1 + k], out[k], (nfds + 63) / 64 * 8);
               r = c; }
        break; }
    case 78: { char *s = gstr(x[1]); if (!s) { r = -EFAULT; break; } char l[4096]; ssize_t n;
               if (!strcmp(s, "/proc/self/exe")) { n = strlen(exe); memcpy(l, exe, n); } else n = readlinkat(DIRFD(a0), rpath(s, b1), l, sizeof l);
               if (n < 0) r = -errno; else { r = (uint64_t)n < x[3] ? n : (long)x[3]; TO(x[2], l, r); } break; }
    case 79: { PATH(p, 1, b1); r = RET(fstatat(DIRFD(a0), p, &st, x[3])); if (!r) r = put_stat(x[2], &st); break; }
    case 80: r = RET(fstat(a0, &st)); if (!r) r = put_stat(x[1], &st); break;
    case 81: sync(); r = 0; break;
    case 82: r = RET(fsync(a0)); break;
    case 83: r = RET(fdatasync(a0)); break;
    case 88: { struct timespec t[2]; if (x[2]) { t[0] = get_ts(x[2]); t[1] = get_ts(x[2] + 16); }
               char *s = x[1] ? gstr(x[1]) : 0; r = RET(s ? utimensat(DIRFD(a0), rpath(s, b1), x[2] ? t : 0, x[3]) : futimens(a0, x[2] ? t : 0)); break; }
    case 93: thread_exit(a0); return;
    case 94: _exit(a0);
    case 96: thr[cur].cleartid = x[0]; r = thr[cur].tid; break;
    case 178: r = thr[cur].tid; break;
    case 98: { int op = a1 & 127; uint32_t val = x[2], v = 0, bits = op == 9 || op == 10 ? (uint32_t)x[5] : -1u;
        if (op == 1 || op == 10) { r = futex_wake(x[0], val, bits); resched = r > 0; break; }
        if (op == 3 || op == 4) { r = futex_wake(x[0], 1 << 20, -1u); break; }   /* requeue: wake all, spurious wakeups are allowed */
        if (op != 0 && op != 9) break;
        if (FROM(&v, x[0], 4)) { r = -EFAULT; break; }
        if (v != val) { r = -EAGAIN; break; }
        int64_t dl = -1;
        if (x[3]) { struct timespec q = get_ts(x[3]); dl = q.tv_sec * 1000000000LL + q.tv_nsec;
            if (op == 0) dl += now_ns();
            else if (a1 & 256) { struct timespec w; clock_gettime(CLOCK_REALTIME, &w); dl += now_ns() - (w.tv_sec * 1000000000LL + w.tv_nsec); } }
        if (nthr < 2) { if (dl < 0) { r = -EAGAIN; break; } int64_t left = dl - now_ns(); if (left > 0) { struct timespec q = {left / 1000000000, left % 1000000000}; nanosleep(&q, 0); } r = -ETIMEDOUT; break; }
        thr[cur].futex = x[0]; thr[cur].bits = bits; thr[cur].deadline = dl; regs.x[0] = 0; park(T_FUTEX); return; }
    case 133: {                                                   /* rt_sigsuspend: only SIGCHLD can wake it */
        if (sigs[SIGCHLD].handler < 2) { pause(); r = -EINTR; break; }
        siginfo_t si; waitid(P_ALL, 0, &si, WEXITED | WNOWAIT);
        regs.x[0] = -EINTR; lastkid = si.si_pid; push_sigchld();
        return; }
    case 134: { if (a0 < 1 || a0 > 64) { r = -EINVAL; break; } if (x[2]) TO(x[2], &sigs[a0], 32); if (x[1]) FROM(&sigs[a0], x[1], 32); r = 0; break; }
    case 139: regs = thr[cur].sigsaved; return;
    case 99: case 132: case 135: case 167: case 223: r = 0; break;   /* signals are not delivered to handlers */
    case 101: case 115: { struct timespec q = get_ts(x[nr == 101 ? 0 : 2]); int clk = nr == 101 ? CLOCK_MONOTONIC : a0, abs = nr == 101 ? 0 : a1 & 1;
        if (nthr < 2) { r = -clock_nanosleep(clk, abs, &q, 0); break; }
        int64_t now = now_ns(), dl = thr[cur].deadline;
        if (!dl) { dl = q.tv_sec * 1000000000LL + q.tv_nsec; struct timespec c; if (abs) { clock_gettime(clk, &c); dl += now - (c.tv_sec * 1000000000LL + c.tv_nsec); } else dl += now; }
        if (now < dl) { thr[cur].deadline = dl; retry(-1, 0, dl); return; }
        thr[cur].deadline = 0; r = 0; break; }
    case 113: r = RET(clock_gettime(a0, &ts)); if (!r) r = put_ts(x[1], &ts); break;
    case 114: ts = (struct timespec){0, 1}; r = x[1] ? put_ts(x[1], &ts) : 0; break;
    case 124: r = 0; resched = 1; break;
    case 123: { uint64_t mask = 1; r = TO(x[2], &mask, 8) ? -EFAULT : 8; break; }   /* one CPU */
    case 283: r = 0; break;
    case 129: case 130: case 131: { int pid = a0, sig = nr == 131 ? (int)x[2] : a1;
               if (sig == SIGABRT && (pid == getpid() || pid >= 0x200000)) _exit(134);
               if (pid >= 0x200000) { r = 0; break; }
               r = RET(kill(pid, sig)); break; }
    case 148: case 150: { uint32_t id = nr == 148 ? getuid() : getgid(); TO(x[0], &id, 4); TO(x[1], &id, 4); TO(x[2], &id, 4); r = 0; break; }
    case 90: { char z[24] = {0}; r = x[1] ? TO(x[1], z, sizeof z) : 0; break; }   /* capget: none */
    case 154: r = RET(setpgid(a0, a1)); break;
    case 155: r = RET(getpgid(a0)); break;
    case 157: r = RET(setsid()); break;
    case 158: r = 0; break;
    case 160: { struct utsname u; uname(&u); strcpy(u.machine, "aarch64"); r = TO(x[0], &u, sizeof u); break; }
    case 163: case 261: { uint64_t lim[2] = {-1ULL, -1ULL}; int res = nr == 163 ? a0 : a1; if (res == 3) lim[0] = STACK_SIZE; if (res == 7) lim[0] = lim[1] = 1024;
               uint64_t o = nr == 163 ? x[1] : x[3]; r = o ? TO(o, lim, 16) : 0; break; }
    case 165: { char z[144] = {0}; r = TO(x[1], z, sizeof z); break; }
    case 166: r = umask(a0); break;
    case 169: { struct timespec n; clock_gettime(CLOCK_REALTIME, &n); int64_t v[2] = {n.tv_sec, n.tv_nsec / 1000}; r = x[0] ? TO(x[0], v, 16) : 0; break; }
    case 172: r = getpid(); break;
    case 211: if (would_block(a0, POLLOUT)) return; r = do_msg(a0, x[1], x[2], 1); break;
    case 212: if (would_block(a0, POLLIN)) return; r = do_msg(a0, x[1], x[2], 0); break;
    case 269: { r = 0; for (uint64_t i = 0; i < x[2]; i++) { long long c = do_msg(a0, x[1] + 64 * i, x[3], 1); if (c < 0) { if (!i) r = c; break; } uint32_t l = c; TO(x[1] + 64 * i + 56, &l, 4); r = i + 1; } break; }
    case 173: r = getppid(); break;
    case 174: r = getuid(); break;
    case 175: r = geteuid(); break;
    case 176: r = getgid(); break;
    case 177: r = getegid(); break;
    case 179: { char z[112] = {0}; uint64_t ram = 1ULL << 30; uint32_t unit = 1; memcpy(z + 32, &ram, 8); memcpy(z + 40, &ram, 8); memcpy(z + 104, &unit, 4); r = TO(x[0], z, sizeof z); break; }
    case 198: if (tor && a0 != AF_UNIX && a0 != AF_INET && a0 != AF_INET6 && a0 != 16) { r = -EAFNOSUPPORT; break; } r = RET(socket(a0, a1, x[2])); break;
    case 199: { int p[2]; r = RET(socketpair(a0, a1, x[2], p)); if (!r) TO(x[3], p, 8); break; }
    case 200: case 203: { char sa[128]; uint32_t n = x[2] < 128 ? x[2] : 128; FROM(sa, x[1], n); if (nr == 203 && dns_attach(a0, sa)) { r = 0; break; } r = RET(nr == 200 ? bind(a0, (void *)sa, n) : connect(a0, (void *)sa, n)); break; }
    case 201: r = RET(listen(a0, a1)); break;
    case 202: case 242: case 204: case 205: { if ((nr == 202 || nr == 242) && would_block(a0, POLLIN)) return; char sa[128]; socklen_t n = sizeof sa;
               r = RET(nr == 204 ? getsockname(a0, (void *)sa, &n) : nr == 205 ? getpeername(a0, (void *)sa, &n) : accept4(a0, (void *)sa, &n, nr == 242 ? x[3] : 0));
               if (r >= 0 && x[1] && x[2]) { uint32_t cap = 0; FROM(&cap, x[2], 4); TO(x[1], sa, cap < n ? cap : n); TO(x[2], &n, 4); } break; }
    case 206: case 207: { if (would_block(a0, nr == 206 ? POLLOUT : POLLIN)) return; static char d[65536]; size_t n = x[2] < sizeof d ? x[2] : sizeof d; char sa[128]; socklen_t sl = sizeof sa;
               if (nr == 206) { if (FROM(d, x[1], n)) { r = -EFAULT; break; } if (x[4]) FROM(sa, x[4], x[5] < 128 ? x[5] : 128); r = sock_send(a0, d, n, x[3], x[4] ? sa : 0, x[4] ? x[5] : 0); }
               else { r = sock_recv(a0, d, n, x[3], x[4] ? sa : 0, x[4] ? &sl : 0); if (r > 0) TO(x[1], d, r); if (r >= 0 && x[4]) { TO(x[4], sa, sl); TO(x[5], &sl, 4); } }
               break; }
    case 208: { char o[256]; uint32_t n = x[4] < 256 ? x[4] : 256; FROM(o, x[3], n); r = RET(setsockopt(a0, a1, x[2], o, n)); break; }
    case 209: { char o[256]; uint32_t n = 0; FROM(&n, x[4], 4); if (n > 256) n = 256; socklen_t l = n; r = RET(getsockopt(a0, a1, x[2], o, &l)); if (!r) { TO(x[3], o, l); TO(x[4], &l, 4); } break; }
    case 210: r = RET(shutdown(a0, a1)); break;
    case 214: {
        uint64_t want = x[0], old = (brk_end + PG - 1) & ~(PG - 1), nw = (want + PG - 1) & ~(PG - 1);
        if (want >= brk_start && want < MMAP_BASE) { if (nw > old) add_vma(old, nw, 3); else if (nw < old) unmap(nw, old); brk_end = want; }
        r = brk_end; break; }
    case 215: unmap(x[0], x[0] + ((x[1] + PG - 1) & ~(PG - 1))); r = 0; break;
    case 216: r = -ENOMEM; break;                                  /* mremap: libc falls back to mmap+copy */
    case 220: r = x[0] & 0x10000 ? new_thread(x) : do_fork(x[0], x[1], x[2], x[3], x[4]); if (!(x[0] & 0x10000) && r > 0) kids++; break;
    case 221: { char *p = gstr(x[0]); if (!p) { r = -EFAULT; break; } char **av = gvec(x[1]), **ev = gvec(x[2]); r = do_exec(p, av, ev, 0); if (!r) return; break; }
    case 222: r = do_mmap(x[0], x[1], x[2], x[3], x[4], x[5]); break;
    case 226: { uint64_t s = x[0], e = s + ((x[1] + PG - 1) & ~(PG - 1)); int prot = x[2] & 7; carve(s, e, prot); walk(root, 3, 0, s, e, prot_leaf, &prot); kw_flush_tlb_all(cpu); r = 0; break; }
    case 233: if (a0 >= 0 && x[2] == 4) { walk(root, 3, 0, x[0], x[0] + x[1], drop_leaf, 0); kw_flush_tlb_all(cpu); } r = 0; break;
    case 260: { int ws = 0; r = RET(waitpid(a0, &ws, x[2] | (nthr > 1 ? WNOHANG : 0))); if (nthr > 1 && r == 0 && !(x[2] & WNOHANG)) { retry(-1, 0, now_ns() + 5000000); return; } if (r > 0 && x[1]) TO(x[1], &ws, 4); if (x[3]) { char z[144] = {0}; TO(x[3], z, sizeof z); } break; }
    case 278: { char d[256]; size_t n = x[1] < 256 ? x[1] : 256; r = getentropy(d, n) ? -errno : (long)n; if (r > 0) TO(x[0], d, n); break; }
    default: if (getenv("KWEMU_STRACE") && nr != 293 && nr != 435 && nr != 291) fprintf(stderr, "kwemu-run: unimplemented syscall %ld\n", nr);
    }
    if (r < 0 && r > -4096 && getenv("KWEMU_STRACE")) fprintf(stderr, "[%ld(%llx,%llx,%llx) = %lld]\n", nr, (long long)x[0], (long long)x[1], (long long)x[2], r);
    x[0] = r;
}
