/* kwemu-run: aarch64 Linux user-mode runner. kwemu emulates the CPU; this file is the
 * "kernel": demand-paged guest memory taken from host RAM, ELF loading, and syscalls
 * forwarded to the host kernel. fork = spawn a new kwemu-run and hand it the state.
 * Not supported: threads, guest signal handlers, shared writable mappings. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <poll.h>
#include <spawn.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/uio.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/utsname.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/syscall.h>
#include <kw_emu.h>
extern char **environ;

#define PG 4096ULL
#define STATE_FD 250
#define STACK_TOP 0x7ffffff00000ULL
#define STACK_SIZE (8ULL << 20)
#define INTERP_BASE 0x7f0000000000ULL
#define PIE_BASE 0x555500000000ULL
#define MMAP_BASE 0x600000000000ULL

struct vma { uint64_t start, end; int prot; };
static struct vma *vmas; static int nvma, capvma;
static uint64_t *root, brk_start, brk_end, mmap_next = MMAP_BASE;
static struct kw_cpu *cpu; static struct kw_regs regs;
static char exe[4096]; static const char *sysroot = "";
#define TRAMPOLINE 0x7fffffff0000ULL   /* holds: mov x8,#139; svc #0 (rt_sigreturn) */
static struct { uint64_t handler, flags, restorer, mask; } sigs[65];
static int kids; static pid_t lastkid;   /* children not yet reported by SIGCHLD */

/* ---- threads: green threads on one host thread; the running one lives in `regs` ---- */
#define MAXTHR 128
enum { T_FREE, T_RUN, T_FUTEX, T_RETRY };
static struct thr { struct kw_regs regs; int tid, state, fd; short ev; uint64_t cleartid, futex; uint32_t bits; int64_t deadline, wake; struct kw_regs sigsaved; } thr[MAXTHR];
static int cur, nthr = 1, resched, tidseq;
static int tor;                                   /* KWEMU_TOR=1: all guest TCP through Tor */
int torwrap_enabled(void) { return tor; }
int torwrap_name(const char *host); char **torwrap_names(int *n);
static int64_t now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }
static void reset_threads(void) { memset(thr, 0, sizeof thr); cur = 0; nthr = 1; thr[0].state = T_RUN; thr[0].tid = getpid(); }
static void die(const char *m) { fprintf(stderr, "kwemu-run: %s\n", m); _exit(127); }

/* ---- guest memory ---- */
static void *freepages;
static void *page_alloc(void) {
    if (!freepages) {
        char *c = aligned_alloc(PG, 256 * PG);
        if (!c) { c = aligned_alloc(PG, PG); if (!c) return 0; memset(c, 0, PG); return c; }
        for (int i = 0; i < 256; i++) { *(void **)(c + i * PG) = freepages; freepages = c + i * PG; }
    }
    void *p = freepages; freepages = *(void **)p; memset(p, 0, PG); return p;
}
static void page_free(void *p) { *(void **)p = freepages; freepages = p; }
static uint64_t *pte_of(uint64_t va, int create) {
    uint64_t *t = root;
    for (int l = 3; l > 0; l--) {
        uint64_t *e = &t[(va >> (12 + 9 * l)) & 511];
        if (!*e) { if (!create) return 0; void *n = page_alloc(); if (!n) die("out of memory"); *e = ((uint64_t)(uintptr_t)n >> 12 << 10) | 1; }
        t = (uint64_t *)(uintptr_t)(*e >> 10 << 12);
    }
    return &t[(va >> 12) & 511];
}
static uint64_t mkpte(void *p, int prot) {
    uint64_t f = 1 | 16 | 64;                       /* V U A */
    if (prot & 1) f |= 2; if (prot & 2) f |= 4 | 2 | 128; if (prot & 4) f |= 8;
    if (!prot) f = 1 | 2 | 64;                      /* PROT_NONE: kernel-only page */
    return ((uint64_t)(uintptr_t)p >> 12 << 10) | f;
}
#define PTE_PAGE(e) ((char *)(uintptr_t)((e) >> 10 << 12))
static struct vma *find_vma(uint64_t a) { for (int i = 0; i < nvma; i++) if (a >= vmas[i].start && a < vmas[i].end) return &vmas[i]; return 0; }
static void add_vma(uint64_t s, uint64_t e, int prot) {
    if (nvma == capvma) { capvma = capvma * 2 + 64; vmas = realloc(vmas, capvma * sizeof *vmas); if (!vmas) die("out of memory"); }
    vmas[nvma++] = (struct vma){s, e, prot};
}
/* call fn on every existing leaf in [s,e), skipping absent tables quickly */
static void walk(uint64_t *t, int l, uint64_t base, uint64_t s, uint64_t e, void (*fn)(uint64_t, uint64_t *, void *), void *arg) {
    uint64_t span = 1ULL << (12 + 9 * l);
    for (int i = 0; i < 512; i++) {
        uint64_t a = base + i * span;
        if (!t[i] || a + span <= s || a >= e) continue;
        if (l) walk((uint64_t *)PTE_PAGE(t[i]), l - 1, a, s, e, fn, arg); else fn(a, &t[i], arg);
    }
}
static void drop_leaf(uint64_t a, uint64_t *e, void *x) { (void)a; (void)x; page_free(PTE_PAGE(*e)); *e = 0; }
static void prot_leaf(uint64_t a, uint64_t *e, void *x) { (void)a; *e = mkpte(PTE_PAGE(*e), *(int *)x); }
/* remove [s,e) from the vma list; prot >= 0 re-adds it with that protection */
static void carve(uint64_t s, uint64_t e, int prot) {
    int n = nvma;
    for (int i = 0; i < n; i++) {
        struct vma v = vmas[i];
        if (v.end <= s || v.start >= e) continue;
        uint64_t lo = v.start > s ? v.start : s, hi = v.end < e ? v.end : e;
        vmas[i].start = vmas[i].end = 0;
        if (v.start < lo) add_vma(v.start, lo, v.prot);
        if (v.end > hi) add_vma(hi, v.end, v.prot);
        if (prot >= 0) add_vma(lo, hi, prot);
    }
    int j = 0; for (int i = 0; i < nvma; i++) if (vmas[i].end) vmas[j++] = vmas[i]; nvma = j;
}
static void unmap(uint64_t s, uint64_t e) { walk(root, 3, 0, s, e, drop_leaf, 0); carve(s, e, -1); kw_flush_tlb_all(cpu); }
static char *fault_in(uint64_t a, int write) {
    struct vma *v = find_vma(a);
    if (!v || !v->prot || (write && !(v->prot & 2))) return 0;
    uint64_t *e = pte_of(a & ~(PG - 1), 1);
    if (!*e) { void *p = page_alloc(); if (!p) die("out of memory"); *e = mkpte(p, v->prot); kw_flush_tlb_range(cpu, a & ~(PG - 1), (a & ~(PG - 1)) + PG); }
    return PTE_PAGE(*e) + (a & (PG - 1));
}
static int copy(uint64_t g, void *h, size_t n, int to_guest) {
    char *b = h;
    while (n) {
        char *p = fault_in(g, to_guest); if (!p) return -EFAULT;
        size_t c = PG - (g & (PG - 1)); if (c > n) c = n;
        if (to_guest) memcpy(p, b, c); else memcpy(b, p, c);
        g += c; b += c; n -= c;
    }
    return 0;
}
#define TO(g, h, n) copy((g), (void *)(h), (n), 1)
#define FROM(h, g, n) copy((g), (void *)(h), (n), 0)
static uint64_t get64(uint64_t g) { uint64_t v = 0; FROM(&v, g, 8); return v; }
static char *gstr(uint64_t g) {
    size_t cap = 128, n = 0; char *s = malloc(cap);
    for (;;) {
        if (n == cap) s = realloc(s, cap *= 2);
        if (!s || FROM(s + n, g + n, 1)) { free(s); return 0; }
        if (!s[n]) return s;
        n++;
    }
}

/* ---- paths: under the sysroot if present there, else the host's ---- */
static const char *rpath(const char *p, char *out) {
    struct stat st; char cur[4096], link[4096];
    if (!*sysroot || p[0] != '/' || !strncmp(p, "/proc", 5) || !strncmp(p, "/dev", 4) || !strncmp(p, "/sys", 4)) return p;
    snprintf(cur, sizeof cur, "%s", p);
    for (int i = 0; i < 16; i++) {
        snprintf(out, 4096, "%s%s", sysroot, cur);
        if (lstat(out, &st)) return p;
        if (!S_ISLNK(st.st_mode)) return out;
        ssize_t n = readlink(out, link, sizeof link - 1); if (n < 0) return p; link[n] = 0;
        if (link[0] == '/') snprintf(cur, sizeof cur, "%s", link);
        else { char *s = strrchr(cur, '/'); snprintf(s + 1, sizeof cur - (s + 1 - cur), "%s", link); }
    }
    return out;
}

/* ---- ELF loading ---- */
struct ehdr { unsigned char ident[16]; uint16_t type, machine; uint32_t version; uint64_t entry, phoff, shoff; uint32_t flags; uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx; };
struct phdr { uint32_t type, flags; uint64_t offset, vaddr, paddr, filesz, memsz, align; };
struct image { uint64_t entry, phdr, phnum, base, end; char interp[256]; };
static int is_a64(const unsigned char *h, ssize_t n) { return n >= 20 && !memcmp(h, "\177ELF\2\1", 6) && h[18] == 183 && !h[19]; }
static int load_elf(int fd, uint64_t pie, struct image *im) {
    struct ehdr eh; if (pread(fd, &eh, sizeof eh, 0) != sizeof eh || !is_a64((void *)&eh, sizeof eh)) return -ENOEXEC;
    uint64_t bias = eh.type == 3 ? pie : 0; memset(im, 0, sizeof *im); im->base = bias; im->entry = eh.entry + bias; im->phnum = eh.phnum;
    for (int i = 0; i < eh.phnum; i++) {
        struct phdr ph; if (pread(fd, &ph, sizeof ph, eh.phoff + i * sizeof ph) != sizeof ph) return -ENOEXEC;
        if (ph.type == 3) { size_t n = ph.filesz < 255 ? ph.filesz : 255; if (pread(fd, im->interp, n, ph.offset) != (ssize_t)n) return -ENOEXEC; }
        if (ph.type != 1) continue;
        uint64_t va = ph.vaddr + bias, s = va & ~(PG - 1), e = (va + ph.memsz + PG - 1) & ~(PG - 1);
        int prot = (ph.flags & 4 ? 1 : 0) | (ph.flags & 2 ? 2 : 0) | (ph.flags & 1 ? 4 : 0);
        struct vma *old = find_vma(s); if (old) { prot |= old->prot; }
        carve(s, e, -1); add_vma(s, e, prot | 2);
        char buf[4096];
        for (uint64_t o = 0; o < ph.filesz; ) {
            size_t c = ph.filesz - o < sizeof buf ? ph.filesz - o : sizeof buf;
            if (pread(fd, buf, c, ph.offset + o) != (ssize_t)c || TO(va + o, buf, c)) return -ENOEXEC;
            o += c;
        }
        int fin = prot; carve(s, e, fin); walk(root, 3, 0, s, e, prot_leaf, &fin);
        if (ph.offset <= eh.phoff && eh.phoff < ph.offset + ph.filesz) im->phdr = va + (eh.phoff - ph.offset);
        if (e > im->end) im->end = e;
    }
    return 0;
}
/* torsocks works by LD_PRELOAD: anything that ignores it would connect directly, so refuse to run it */
static int torified(char **envp) { for (; *envp; envp++) if (!strncmp(*envp, "LD_PRELOAD=", 11) && strstr(*envp, "libtorsocks")) return 1; return 0; }
static int leak(const char *what, const char *path) { fprintf(stderr, "kwemu-run: torsocks: refusing %s %s (it would bypass Tor)\n", what, path); return -EPERM; }
/* replace the guest image; returns only on error (negative errno) or 0 on success */
static int do_exec(const char *path, char **argv, char **envp, int depth) {
    char b1[4096], b2[4096]; if (!strcmp(path, "/proc/self/exe") && exe[0]) path = strdup(exe);
    const char *real = rpath(path, b1);
    int fd = open(real, O_RDONLY | O_CLOEXEC); if (fd < 0) return -errno;
    unsigned char h[256] = {0}; ssize_t n = pread(fd, h, 255, 0);
    struct stat st; if (fstat(fd, &st) || !(st.st_mode & 0111) || S_ISDIR(st.st_mode)) { close(fd); return -EACCES; }
    if (n > 2 && h[0] == '#' && h[1] == '!' && depth < 4) {
        close(fd); char *line = (char *)h + 2; line[strcspn(line, "\n")] = 0;
        while (*line == ' ') line++; char *arg = strchr(line, ' '); if (arg) { *arg++ = 0; while (*arg == ' ') arg++; }
        int argc = 0; while (argv[argc]) argc++;
        char **nv = malloc((argc + 4) * sizeof *nv); int k = 0;
        nv[k++] = line; if (arg && *arg) nv[k++] = arg; nv[k++] = (char *)path;
        for (int i = 1; i < argc; i++) nv[k++] = argv[i]; nv[k] = 0;
        return do_exec(line, nv, envp, depth + 1);
    }
    if (n >= 4 && !memcmp(h, "\0asm", 4)) { close(fd); if (tor || torified(envp)) return leak("native program", path); execve(real, argv, envp); return -errno; }   /* native program */
    if (!is_a64(h, n)) { close(fd); return -ENOEXEC; }
    if (torified(envp)) {
        struct ehdr eh; struct phdr ph; int dyn = 0;
        if (pread(fd, &eh, sizeof eh, 0) == sizeof eh)
            for (int i = 0; i < eh.phnum; i++) if (pread(fd, &ph, sizeof ph, eh.phoff + i * sizeof ph) == sizeof ph && ph.type == 3) dyn = 1;
        if (!dyn) { close(fd); return leak("static binary", path); }
    }
    /* point of no return */
    for (int i = 3; i < 256; i++) { int f = fcntl(i, F_GETFD); if (f >= 0 && (f & FD_CLOEXEC) && i != fd) close(i); }
    reset_threads(); unmap(0, 1ULL << 47); mmap_next = MMAP_BASE;
    struct image im, in; if (load_elf(fd, PIE_BASE, &im)) die("bad ELF"); close(fd);
    uint64_t entry = im.entry, ibase = 0;
    if (im.interp[0]) {
        int ifd = open(rpath(im.interp, b2), O_RDONLY | O_CLOEXEC);
        if (ifd < 0) die("dynamic loader not found: install libc6 with kwdeb, or set KWEMU_ROOT");
        if (load_elf(ifd, INTERP_BASE, &in)) die("bad dynamic loader"); close(ifd); entry = in.entry; ibase = INTERP_BASE;
    }
    if (real[0] == '/') snprintf(exe, sizeof exe, "%s", real);
    else { char cwd[2048]; if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, ""); snprintf(exe, sizeof exe, "%s/%s", cwd, real); }
    brk_start = brk_end = im.end;
    add_vma(STACK_TOP - STACK_SIZE, STACK_TOP, 3);
    uint64_t sp = STACK_TOP;
    static const uint32_t tramp[2] = {0xd2801168, 0xd4000001};
    add_vma(TRAMPOLINE, TRAMPOLINE + PG, 3); TO(TRAMPOLINE, tramp, 8);
    { int rx = 5; carve(TRAMPOLINE, TRAMPOLINE + PG, rx); walk(root, 3, 0, TRAMPOLINE, TRAMPOLINE + PG, prot_leaf, &rx); }
    memset(sigs, 0, sizeof sigs);
#define PUSH(src, len) (sp -= (len), TO(sp, src, len), sp)
    unsigned char rnd[16]; if (getentropy(rnd, 16)) memset(rnd, 7, 16);
    uint64_t arnd = PUSH(rnd, 16), aplat = PUSH("aarch64", 8), afn = PUSH(path, strlen(path) + 1);
    int argc = 0, envc = 0; while (argv[argc]) argc++; while (envp[envc]) envc++;
    uint64_t *vec = calloc(argc + envc + 64, 8); int k = 0; vec[k++] = argc;
    for (int i = 0; i < argc; i++) vec[k++] = PUSH(argv[i], strlen(argv[i]) + 1);
    vec[k++] = 0;
    for (int i = 0; i < envc; i++) vec[k++] = PUSH(envp[i], strlen(envp[i]) + 1);
    vec[k++] = 0;
    uint64_t aux[] = {3, im.phdr, 4, 56, 5, im.phnum, 6, PG, 7, ibase, 9, im.entry, 11, getuid(), 12, geteuid(), 13, getgid(), 14, getegid(),
                      15, aplat, 16, 3 /* FP|ASIMD */, 17, 100, 23, 0, 25, arnd, 31, afn, 0, 0};
    memcpy(vec + k, aux, sizeof aux); k += sizeof aux / 8;
    sp = (sp - k * 8) & ~15ULL; TO(sp, vec, k * 8); free(vec);
    memset(&regs, 0, sizeof regs); regs.sp = sp; regs.pc = entry;
    kw_set_pgd(cpu, (uint64_t)(uintptr_t)root);
    return 0;
}

/* ---- fork: hand the whole guest to a new kwemu-run over a pipe ---- */
static int wfd;
static void xwrite(const void *p, size_t n) { const char *c = p; while (n) { ssize_t r = write(wfd, c, n); if (r <= 0) { if (errno == EINTR) continue; return; } c += r; n -= r; } }
static void xread(int fd, void *p, size_t n) { char *c = p; while (n) { ssize_t r = read(fd, c, n); if (r <= 0) die("fork: short state"); c += r; n -= r; } }
static void send_leaf(uint64_t a, uint64_t *e, void *x) { (void)x; xwrite(&a, 8); xwrite(PTE_PAGE(*e), PG); }
struct state { struct kw_regs regs; uint64_t brk_start, brk_end, mmap_next, ctid; int nvma; unsigned char cloexec[32]; char exe[4096], sysroot[4096]; unsigned char sigs[sizeof sigs]; };
static long do_fork(uint64_t flags, uint64_t newsp, uint64_t ptid, uint64_t tls, uint64_t ctid) {
    if (flags & 0x10000) return -ENOSYS;                  /* CLONE_THREAD */
    static struct state s; int p[2]; pid_t pid;
    memset(&s, 0, sizeof s); s.regs = regs; s.regs.x[0] = 0; if (newsp) s.regs.sp = newsp; if (flags & 0x80000) s.regs.tpidr_el0 = tls;
    s.brk_start = brk_start; s.brk_end = brk_end; s.mmap_next = mmap_next; s.nvma = nvma; s.ctid = flags & 0x01000000 ? ctid : 0;
    memcpy(s.sigs, sigs, sizeof sigs); strcpy(s.exe, exe); snprintf(s.sysroot, sizeof s.sysroot, "%s", sysroot);
    for (int i = 0; i < 248; i++) { int f = fcntl(i, F_GETFD); if (f >= 0 && (f & FD_CLOEXEC)) { s.cloexec[i / 8] |= 1 << (i % 8); fcntl(i, F_SETFD, 0); } }
    int err = 0;
    if (pipe(p)) err = errno;
    else {
        fcntl(p[1], F_SETFD, FD_CLOEXEC);
        posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, p[0], STATE_FD);
        char *av[] = {"kwemu-run", "--resume", 0};
        char self[4096]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n > 0) self[n] = 0; else strcpy(self, "/usr/bin/kwemu-run");
        err = posix_spawn(&pid, self, &fa, 0, av, environ);
        posix_spawn_file_actions_destroy(&fa); close(p[0]);
        if (!err) {
            wfd = p[1]; xwrite(&s, sizeof s);
            int nn; char **nm = torwrap_names(&nn); xwrite(&nn, sizeof nn);
            for (int i = 0; i < nn; i++) { int l = strlen(nm[i]) + 1; xwrite(&l, sizeof l); xwrite(nm[i], l); } xwrite(vmas, nvma * sizeof *vmas);
            walk(root, 3, 0, 0, 1ULL << 47, send_leaf, 0); uint64_t end = -1; xwrite(&end, 8);
        }
        close(p[1]);
    }
    for (int i = 0; i < 248; i++) if (s.cloexec[i / 8] & (1 << (i % 8))) fcntl(i, F_SETFD, FD_CLOEXEC);
    if (err) return -err;
    if (flags & 0x00100000) { uint32_t t = pid; TO(ptid, &t, 4); }
    return pid;
}
static void resume(void) {
    static struct state s; xread(STATE_FD, &s, sizeof s);
    int nn; xread(STATE_FD, &nn, sizeof nn);
    for (int i = 0; i < nn; i++) { int l; char h[256]; xread(STATE_FD, &l, sizeof l); if (l > 256) die("bad state"); xread(STATE_FD, h, l); torwrap_name(h); }
    regs = s.regs; brk_start = s.brk_start; brk_end = s.brk_end; mmap_next = s.mmap_next;
    memcpy(sigs, s.sigs, sizeof sigs); strcpy(exe, s.exe); static char sr[4096]; strcpy(sr, s.sysroot); sysroot = sr;
    for (int i = 0; i < s.nvma; i++) { struct vma v; xread(STATE_FD, &v, sizeof v); add_vma(v.start, v.end, v.prot); }
    for (;;) {
        uint64_t a; xread(STATE_FD, &a, 8); if (a == (uint64_t)-1) break;
        struct vma *v = find_vma(a); void *p = page_alloc(); if (!p) die("out of memory");
        xread(STATE_FD, p, PG); *pte_of(a, 1) = mkpte(p, v ? v->prot : 0);
    }
    close(STATE_FD);
    for (int i = 0; i < 248; i++) if (s.cloexec[i / 8] & (1 << (i % 8))) fcntl(i, F_SETFD, FD_CLOEXEC);
    if (s.ctid) { uint32_t t = getpid(); TO(s.ctid, &t, 4); }
    kw_set_pgd(cpu, (uint64_t)(uintptr_t)root);
}
#include "syscalls.h"

/* run the guest's SIGCHLD handler on the current thread; rt_sigreturn comes back to `regs` */
static void push_sigchld(void) {
    char zero[128] = {0}; uint64_t sp = (regs.sp - 4096) & ~15ULL; TO(sp, zero, sizeof zero);
    thr[cur].sigsaved = regs;
    regs.x[0] = SIGCHLD; regs.x[1] = regs.x[2] = sp; regs.x[30] = TRAMPOLINE; regs.sp = sp; regs.pc = sigs[SIGCHLD].handler;
}
/* asynchronous delivery for multithreaded programs (event loops that wait for a child) */
static int check_children(void) {
    static int64_t last; int64_t now = now_ns();
    if (!kids || sigs[SIGCHLD].handler < 2 || now - last < 5000000) return 0;
    last = now; siginfo_t si; memset(&si, 0, sizeof si);
    if (waitid(P_ALL, 0, &si, WEXITED | WNOWAIT | WNOHANG)) { if (errno == ECHILD) kids = 0; return 0; }
    if (!si.si_pid || si.si_pid == lastkid) return 0;
    lastkid = si.si_pid; return 1;
}
/* interrupt one thread: a parked syscall returns EINTR */
static void interrupt(int i) {
    struct thr *t = &thr[i]; if (i != cur) { thr[cur].regs = regs; cur = i; regs = t->regs; }
    if (t->state == T_RETRY) { regs.pc += 4; regs.x[0] = -EINTR; }
    if (t->state == T_FUTEX) regs.x[0] = -EINTR;
    t->state = T_RUN; t->deadline = 0; push_sigchld();
}

/* pick the next thread to run, sleeping in the host if all are waiting */
static void schedule(void) {
    if (thr[cur].state != T_FREE) thr[cur].regs = regs;
    kw_clear_reservation(cpu);
    for (;;) {
        int64_t now = now_ns(), next = -1; struct pollfd pf[MAXTHR]; int n = 0;
        if (check_children()) { for (int i = 0; i < MAXTHR; i++) if (thr[i].state != T_FREE) { interrupt(i); return; } }
        for (int k = 1; k <= MAXTHR; k++) {
            int i = (cur + k) % MAXTHR; struct thr *t = &thr[i];
            if (t->state == T_FUTEX && t->deadline >= 0 && now >= t->deadline) { t->regs.x[0] = -ETIMEDOUT; t->state = T_RUN; t->deadline = 0; }
            if (t->state == T_RETRY) {
                struct pollfd q = {t->fd, t->ev, 0};
                if ((t->fd >= 0 && poll(&q, 1, 0) > 0) || (t->wake >= 0 && now >= t->wake)) t->state = T_RUN;
            }
            if (t->state == T_RUN) { cur = i; regs = t->regs; return; }
            int64_t w = t->state == T_FUTEX ? t->deadline : t->state == T_RETRY ? t->wake : -1;
            if (w >= 0 && (next < 0 || w < next)) next = w;
            if (t->state == T_RETRY && t->fd >= 0) pf[n++] = (struct pollfd){t->fd, t->ev, 0};
        }
        if (!n && next < 0) die("all threads are waiting on each other (deadlock)");
        int ms = next < 0 ? -1 : (int)((next - now) / 1000000 + 1);
        if (kids && sigs[SIGCHLD].handler > 1 && (ms < 0 || ms > 10)) ms = 10;
        poll(pf, n, ms);
    }
}

int main(int argc, char **argv) {
    cpu = aligned_alloc(16, KW_CPU_SIZE); root = page_alloc();
    if (!cpu || !root) die("out of memory");
    memset(cpu, 0, KW_CPU_SIZE); kw_cpu_init(cpu);
    reset_threads(); tor = getenv("KWEMU_TOR") != 0;       /* the host environment: the guest cannot change it */
    if (argc == 2 && !strcmp(argv[1], "--resume")) resume();
    else {
        int i = 1; const char *r = getenv("KWEMU_ROOT");
        if (i + 1 < argc && !strcmp(argv[i], "-L")) { r = argv[i + 1]; i += 2; }
        struct stat st; if (!r && !stat("/var/lib/kwemu/root", &st)) r = "/var/lib/kwemu/root";
        sysroot = r ? r : "";
        if (i >= argc) { fprintf(stderr, "usage: kwemu-run [-L root] aarch64-program [args]\n"); return 2; }
        const char *prog = argv[i]; static char found[4096];
        if (!strchr(prog, '/')) {
            const char *dirs[] = {"/usr/bin", "/bin", "/usr/sbin", "/usr/games"};
            for (int d = 0; d < 4; d++) { snprintf(found, sizeof found, "%s%s/%s", sysroot, dirs[d], prog); if (!access(found, X_OK)) { snprintf(found, sizeof found, "%s/%s", dirs[d], prog); prog = found; break; } }
        }
        int e = do_exec(prog, argv + i, environ, 0);
        if (e) { fprintf(stderr, "kwemu-run: %s: %s\n", prog, strerror(-e)); return 126; }
    }
    for (;;) {
        cpu->budget = nthr > 1 ? 200000 : 1 << 20;
        switch (kw_run(cpu, &regs)) {
        case KW_EV_BUDGET: case KW_EV_INTERRUPT: if (nthr > 1) { thr[cur].regs = regs; if (check_children()) push_sigchld(); schedule(); } break;
        case KW_EV_SYSCALL: resched = 0; syscall_dispatch(); kw_clear_reservation(cpu); if (resched) schedule(); break;
        case KW_EV_FAULT: {
            uint64_t a = cpu->ev.addr; int w = cpu->ev.access == KW_ACCESS_WRITE;
            if (!fault_in(a, w)) { fprintf(stderr, "kwemu-run: segfault at %llx pc %llx\n", (unsigned long long)a, (unsigned long long)regs.pc); return 139; }
            break; }
        default:
            fprintf(stderr, "kwemu-run: bad instruction %08llx at %llx\n", (unsigned long long)cpu->ev.insn, (unsigned long long)regs.pc); return 132;
        }
    }
}
