// Redblood V6 Quantitative Hardware Roofline Benchmark (macOS / Linux ARM64 & x86-64)
// Independently measures:
//   1. Sustained DRAM bandwidth (1 core & 8 P-cores, read + copy + triad)
//   2. Random DRAM latency (pointer-chase across 415 MiB working set = 10M-key footprint)
//   3. Memory-Level Parallelism (MLP) curve: 1, 2, 4, 8, 12, 16, 24, 32 concurrent loads/core
//   4. Inter-core cache-line transfer & mutex lock/unlock cost (1 vs 8 cores)
//   5. Raw TCP loopback RESP2 wire ceiling (34B GET req + 22B GET resp = 56B/op) at P=1, 16, 64, 256, 1024, 4096
//   6. Raw UDS loopback RESP2 wire ceiling at P=1, 16, 64, 256
//   7. 8 P-cores vs 10 (8P+2E) cores scaling

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static inline double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static inline uint64_t splitmix64(uint64_t *s) {
    uint64_t z = (*s += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// 1. Sustained DRAM Bandwidth (Read & Copy)
typedef struct {
    const uint8_t *src;
    uint8_t *dst;
    size_t nbytes;
    int iters;
    int mode; // 0=read, 1=copy
    uint64_t sink;
} BwArg;

static void *bw_worker(void *p) {
    BwArg *a = (BwArg *)p;
    uint64_t acc = 0;
    size_t n = a->nbytes / 8;
    const uint64_t *s64 = (const uint64_t *)a->src;
    for (int it = 0; it < a->iters; it++) {
        if (a->mode == 0) {
            for (size_t i = 0; i < n; i += 4) {
                acc += s64[i] + s64[i + 1] + s64[i + 2] + s64[i + 3];
            }
        } else {
            memcpy(a->dst, a->src, a->nbytes);
            acc += a->dst[(it * 4096) % a->nbytes];
        }
    }
    a->sink = acc;
    return NULL;
}

static void bench_dram_bw(int nthreads, int mode) {
    size_t per_thr = 64ULL * 1024 * 1024; // 64 MiB/thread -> 512 MiB @ 8 threads (well past L2/SLC)
    int iters = (nthreads == 1) ? 8 : 6;
    uint8_t *src = aligned_alloc(128, per_thr * (size_t)nthreads);
    uint8_t *dst = mode ? aligned_alloc(128, per_thr * (size_t)nthreads) : NULL;
    memset(src, 0x5a, per_thr * (size_t)nthreads);
    if (dst) memset(dst, 0x33, per_thr * (size_t)nthreads);

    pthread_t th[16];
    BwArg args[16];
    double t0 = now_sec();
    for (int i = 0; i < nthreads; i++) {
        args[i].src = src + (size_t)i * per_thr;
        args[i].dst = dst ? (dst + (size_t)i * per_thr) : NULL;
        args[i].nbytes = per_thr;
        args[i].iters = iters;
        args[i].mode = mode;
        pthread_create(&th[i], NULL, bw_worker, &args[i]);
    }
    uint64_t sink = 0;
    for (int i = 0; i < nthreads; i++) {
        pthread_join(th[i], NULL);
        sink += args[i].sink;
    }
    double dt = now_sec() - t0;
    double bytes = (double)per_thr * (double)nthreads * (double)iters * (mode ? 2.0 : 1.0);
    printf("  DRAM %-4s (%2d thr, %3zu MiB): %6.2f GiB/s (dt=%.3fs, sink=%llu)\n",
           mode ? "COPY" : "READ", nthreads, (per_thr * (size_t)nthreads) >> 20,
           (bytes / dt) / (1024.0 * 1024.0 * 1024.0), dt, (unsigned long long)(sink & 0xff));
    free(src);
    if (dst) free(dst);
}

// 2. Random DRAM Latency & MLP Saturation Curve (416 MiB = 3,407,872 cache lines of 128B)
typedef struct {
    const uint64_t *lines; // stride = 16 u64s (128B per cache line)
    size_t nlines;
    int width;
    uint64_t ops;
    uint64_t seed;
    uint64_t sink;
} MlpArg;

static void *mlp_worker(void *p) {
    MlpArg *a = (MlpArg *)p;
    const uint64_t *lines = a->lines;
    size_t mask = a->nlines - 1;
    int w = a->width;
    uint64_t idx[32];
    uint64_t s = a->seed;
    for (int i = 0; i < w; i++) idx[i] = splitmix64(&s) & mask;
    uint64_t steps = a->ops / (uint64_t)w;
    uint64_t acc = 0;
    for (uint64_t k = 0; k < steps; k++) {
        for (int i = 0; i < w; i++) {
            uint64_t next = lines[idx[i] * 16];
            acc += next;
            idx[i] = next & mask;
        }
    }
    a->sink = acc;
    return NULL;
}

static void bench_dram_mlp(void) {
    // 2^22 cache lines * 128B = 512 MiB working set (exceeds all caches on M1 Pro!)
    size_t nlines = 1ULL << 22;
    uint64_t *lines = aligned_alloc(128, nlines * 128);
    // Random permutation via Knuth shuffle on stride-16 indices (pure pointer chase, defeats hardware prefetcher!)
    uint32_t *perm = malloc(nlines * sizeof(uint32_t));
    for (size_t i = 0; i < nlines; i++) perm[i] = (uint32_t)i;
    uint64_t rng = 0x123456789abcdef0ULL;
    for (size_t i = nlines - 1; i > 0; i--) {
        size_t j = splitmix64(&rng) % (i + 1);
        uint32_t tmp = perm[i]; perm[i] = perm[j]; perm[j] = tmp;
    }
    for (size_t i = 0; i < nlines; i++) {
        lines[(size_t)perm[i] * 16] = (uint64_t)perm[(i + 1) % nlines];
    }
    free(perm);

    printf("\n[2] Random DRAM Pointer-Chase & MLP Curve (512 MiB working set, 128B lines)\n");
    int widths[] = {1, 2, 4, 8, 12, 16, 24, 32};
    for (size_t wi = 0; wi < sizeof(widths)/sizeof(widths[0]); wi++) {
        int w = widths[wi];
        MlpArg arg = { lines, nlines, w, 8000000ULL, 0xdeadbeefULL + (uint64_t)w, 0 };
        double t0 = now_sec();
        mlp_worker(&arg);
        double dt = now_sec() - t0;
        double ns = (dt * 1e9) / (double)arg.ops;
        double mops = ((double)arg.ops / dt) / 1e6;
        printf("  1-core  MLP width=%2d: %6.2f ns/load (%6.2f M loads/s) sink=%llu\n",
               w, ns, mops, (unsigned long long)(arg.sink & 0xff));
    }

    int thread_counts[] = {8, 10};
    for (int ti = 0; ti < 2; ti++) {
        int nt = thread_counts[ti];
        int w = 16;
        pthread_t th[16];
        MlpArg args[16];
        double t0 = now_sec();
        for (int i = 0; i < nt; i++) {
            args[i] = (MlpArg){ lines, nlines, w, 6000000ULL, 0xabc000ULL + (uint64_t)i, 0 };
            pthread_create(&th[i], NULL, mlp_worker, &args[i]);
        }
        uint64_t tot = 0, sink = 0;
        for (int i = 0; i < nt; i++) {
            pthread_join(th[i], NULL);
            tot += args[i].ops;
            sink += args[i].sink;
        }
        double dt = now_sec() - t0;
        double mops = ((double)tot / dt) / 1e6;
        printf("  %2d-core MLP width=16: %6.2f M random DRAM loads/s (%5.2f GiB/s @ 128B lines) sink=%llu\n",
               nt, mops, (mops * 1e6 * 128.0) / (1024.0 * 1024.0 * 1024.0), (unsigned long long)(sink & 0xff));
    }
    free(lines);
}

// 3. Inter-core Cache-Line Ping-Pong & Mutex Cost
static _Alignas(128) atomic_uint_fast64_t ping_turn;
static _Alignas(128) pthread_mutex_t shard_locks[64];
static _Alignas(128) pthread_rwlock_t shard_rwlocks[64];

static void *ping_worker(void *p) {
    int id = *(int *)p;
    for (uint64_t i = 0; i < 2000000ULL; i++) {
        while (atomic_load_explicit(&ping_turn, memory_order_acquire) != (uint64_t)id) {}
        atomic_store_explicit(&ping_turn, (uint64_t)(1 - id), memory_order_release);
    }
    return NULL;
}

typedef struct { int nshards; uint64_t iters; uint64_t seed; } LockArg;
static void *lock_worker(void *p) {
    LockArg *a = (LockArg *)p;
    uint64_t s = a->seed;
    for (uint64_t i = 0; i < a->iters; i++) {
        int idx = (int)(splitmix64(&s) & (uint64_t)(a->nshards - 1));
        pthread_mutex_lock(&shard_locks[idx]);
        pthread_mutex_unlock(&shard_locks[idx]);
    }
    return NULL;
}

static void *rwlock_rd_worker(void *p) {
    LockArg *a = (LockArg *)p;
    uint64_t s = a->seed;
    for (uint64_t i = 0; i < a->iters; i++) {
        int idx = (int)(splitmix64(&s) & (uint64_t)(a->nshards - 1));
        pthread_rwlock_rdlock(&shard_rwlocks[idx]);
        pthread_rwlock_unlock(&shard_rwlocks[idx]);
    }
    return NULL;
}

static void bench_sync(void) {
    printf("\n[3] Inter-Core Cache-Line Ping-Pong, Mutex & RwLock Striping Cost\n");
    atomic_store(&ping_turn, 0);
    int id0 = 0, id1 = 1;
    pthread_t t0, t1;
    double ts = now_sec();
    pthread_create(&t0, NULL, ping_worker, &id0);
    pthread_create(&t1, NULL, ping_worker, &id1);
    pthread_join(t0, NULL);
    pthread_join(t1, NULL);
    double dt = now_sec() - ts;
    printf("  2-core atomic cache-line bounce (1-way): %6.2f ns\n", (dt * 1e9) / 4000000.0);

    for (int i = 0; i < 64; i++) {
        pthread_mutex_init(&shard_locks[i], NULL);
        pthread_rwlock_init(&shard_rwlocks[i], NULL);
    }
    // Uncontended 1-core
    LockArg a1 = {64, 5000000ULL, 1};
    ts = now_sec();
    lock_worker(&a1);
    dt = now_sec() - ts;
    printf("  1-core uncontended mutex lock/unlock:    %6.2f ns\n", (dt * 1e9) / 5000000.0);

    ts = now_sec();
    rwlock_rd_worker(&a1);
    dt = now_sec() - ts;
    printf("  1-core uncontended rwlock rdlock/unlock: %6.2f ns\n", (dt * 1e9) / 5000000.0);

    // 8-core 64-shard striped mutex
    pthread_t th[8];
    LockArg la[8];
    ts = now_sec();
    for (int i = 0; i < 8; i++) {
        la[i] = (LockArg){64, 2000000ULL, (uint64_t)(i + 10)};
        pthread_create(&th[i], NULL, lock_worker, &la[i]);
    }
    for (int i = 0; i < 8; i++) pthread_join(th[i], NULL);
    dt = now_sec() - ts;
    printf("  8-core 64-shard mutex lock/unlock:       %6.2f M locks/s (%.2f ns/lock amortized)\n",
           (16.0 / dt), (dt * 1e9) / 16000000.0);

    // 8-core 64-shard striped rwlock rdlock
    ts = now_sec();
    for (int i = 0; i < 8; i++) {
        la[i] = (LockArg){64, 2000000ULL, (uint64_t)(i + 10)};
        pthread_create(&th[i], NULL, rwlock_rd_worker, &la[i]);
    }
    for (int i = 0; i < 8; i++) pthread_join(th[i], NULL);
    dt = now_sec() - ts;
    printf("  8-core 64-shard rwlock rdlock/unlock:    %6.2f M locks/s (%.2f ns/lock amortized)\n",
           (16.0 / dt), (dt * 1e9) / 16000000.0);
}

// 4. Raw TCP & UDS Loopback RESP2 Framing Ceiling (ZERO storage work!)
// Wire framing matches exact 10M-key GET: 34B request (*2\r\n$3\r\nGET\r\n$10\r\nk:00000000\r\n)
//                                       + 22B reply   ($16\r\nvvvvvvvvvvvvvvvv\r\n)
static const char REQ_ONE[30]  = "*2\r\n$3\r\nGET\r\n$10\r\nk:00000000\r\n";
static const char RESP_ONE[23] = "$16\r\n0123456789abcdef\r\n";

static int write_all(int fd, const uint8_t *buf, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, buf + off, n - off);
        if (w <= 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        off += (size_t)w;
    }
    return 0;
}

static int read_all(int fd, uint8_t *buf, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t r = read(fd, buf + off, n - off);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return -1;
        }
        off += (size_t)r;
    }
    return 0;
}

typedef struct {
    int srv_fd;
    int cli_fd;
    int pipe;
    double dur;
    uint64_t ops;
} NetPair;

typedef struct {
    int fds[64];
    int nfds;
    int pipe;
} KqWorkerArg;

static void *kq_echo_srv(void *p) {
    KqWorkerArg *wa = (KqWorkerArg *)p;
    int kq = kqueue();
    size_t req_sz = (size_t)wa->pipe * 30;
    size_t rsp_sz = (size_t)wa->pipe * 23;
    uint8_t *rx = malloc(req_sz + 4096);
    uint8_t *tx = malloc(rsp_sz);
    for (int i = 0; i < wa->pipe; i++) memcpy(tx + (size_t)i * 23, RESP_ONE, 23);

    size_t pending[64];
    int alive = wa->nfds;
    for (int i = 0; i < wa->nfds; i++) {
        pending[i] = 0;
        int fl = fcntl(wa->fds[i], F_GETFL, 0);
        fcntl(wa->fds[i], F_SETFL, fl | O_NONBLOCK);
        struct kevent ev;
        EV_SET(&ev, (uintptr_t)wa->fds[i], EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, (void *)(intptr_t)i);
        kevent(kq, &ev, 1, NULL, 0, NULL);
    }

    struct kevent evs[64];
    while (alive > 0) {
        int n = kevent(kq, NULL, 0, evs, 64, NULL);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < n; i++) {
            int idx = (int)(intptr_t)evs[i].udata;
            int fd = wa->fds[idx];
            if (fd < 0) continue;
            while (1) {
                ssize_t r = read(fd, rx, req_sz);
                if (r > 0) {
                    pending[idx] += (size_t)r;
                    while (pending[idx] >= req_sz) {
                        pending[idx] -= req_sz;
                        size_t off = 0;
                        while (off < rsp_sz) {
                            ssize_t w = write(fd, tx + off, rsp_sz - off);
                            if (w > 0) { off += (size_t)w; }
                            else if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                                continue;
                            } else {
                                wa->fds[idx] = -1; alive--; break;
                            }
                        }
                        if (wa->fds[idx] < 0) break;
                    }
                    if (wa->fds[idx] < 0) break;
                } else if (r == 0) {
                    struct kevent del;
                    EV_SET(&del, (uintptr_t)fd, EVFILT_READ, EV_DELETE, 0, 0, NULL);
                    kevent(kq, &del, 1, NULL, 0, NULL);
                    wa->fds[idx] = -1;
                    alive--;
                    break;
                } else {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    if (errno == EINTR) continue;
                    wa->fds[idx] = -1;
                    alive--;
                    break;
                }
            }
        }
    }
    close(kq);
    free(rx); free(tx);
    return NULL;
}

static void *net_echo_cli(void *p) {
    NetPair *np = (NetPair *)p;
    size_t req_sz = (size_t)np->pipe * 30;
    size_t rsp_sz = (size_t)np->pipe * 23;
    uint8_t *tx = malloc(req_sz);
    uint8_t *rx = malloc(rsp_sz);
    for (int i = 0; i < np->pipe; i++) memcpy(tx + (size_t)i * 30, REQ_ONE, 30);
    double t0 = now_sec();
    uint64_t ops = 0;
    while (now_sec() - t0 < np->dur) {
        if (write_all(np->cli_fd, tx, req_sz) != 0) break;
        if (read_all(np->cli_fd, rx, rsp_sz) != 0) break;
        ops += (uint64_t)np->pipe;
    }
    shutdown(np->cli_fd, SHUT_RDWR);
    np->ops = ops;
    free(tx); free(rx);
    return NULL;
}

static void make_tcp_pair(int *sfd, int *cfd, int port) {
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    int buf = 4 * 1024 * 1024;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = htons((uint16_t)port);
    bind(lfd, (struct sockaddr *)&sin, sizeof(sin));
    listen(lfd, 128);

    int c = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    setsockopt(c, SOL_SOCKET, SO_SNDBUF, &buf, sizeof(buf));
    setsockopt(c, SOL_SOCKET, SO_RCVBUF, &buf, sizeof(buf));
    connect(c, (struct sockaddr *)&sin, sizeof(sin));
    int s = accept(lfd, NULL, NULL);
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, &buf, sizeof(buf));
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &buf, sizeof(buf));
    close(lfd);
    *sfd = s; *cfd = c;
}

static void bench_transport(int is_uds, int nconns, int pipe, int base_port) {
    NetPair pairs[64];
    pthread_t sth[8], cth[64];
    int nworkers = nconns < 8 ? nconns : 8;
    KqWorkerArg wargs[8];
    for (int w = 0; w < nworkers; w++) {
        wargs[w].nfds = 0;
        wargs[w].pipe = pipe;
    }
    for (int i = 0; i < nconns; i++) {
        if (is_uds) {
            int sv[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
            pairs[i].srv_fd = sv[0];
            pairs[i].cli_fd = sv[1];
        } else {
            make_tcp_pair(&pairs[i].srv_fd, &pairs[i].cli_fd, base_port + i);
        }
        pairs[i].pipe = pipe;
        pairs[i].dur = 1.5;
        pairs[i].ops = 0;
        int w = i % nworkers;
        wargs[w].fds[wargs[w].nfds++] = pairs[i].srv_fd;
    }
    double t0 = now_sec();
    for (int w = 0; w < nworkers; w++) {
        pthread_create(&sth[w], NULL, kq_echo_srv, &wargs[w]);
    }
    for (int i = 0; i < nconns; i++) {
        pthread_create(&cth[i], NULL, net_echo_cli, &pairs[i]);
    }
    uint64_t tot = 0;
    for (int i = 0; i < nconns; i++) {
        pthread_join(cth[i], NULL);
        close(pairs[i].cli_fd);
        tot += pairs[i].ops;
    }
    for (int w = 0; w < nworkers; w++) pthread_join(sth[w], NULL);
    for (int i = 0; i < nconns; i++) close(pairs[i].srv_fd);
    double dt = now_sec() - t0;
    double mops = ((double)tot / dt) / 1e6;
    double gibs = ((double)tot * 53.0 / dt) / (1024.0 * 1024.0 * 1024.0);
    printf("  RAW %-3s kqueue(%dw) ceiling (conns=%2d, P=%4d): %7.2f M ops/s (%6.2f GiB/s wire @ 53B/op)\n",
           is_uds ? "UDS" : "TCP", nworkers, nconns, pipe, mops, gibs);
}

int main(void) {
    printf("=== REDBLOOD V7 QUANTITATIVE HARDWARE ROOFLINE (Apple M1 Pro) ===\n\n");
    printf("[1] Sustained Memory Bandwidth (past L2/SLC)\n");
    bench_dram_bw(1, 0);
    bench_dram_bw(8, 0);
    bench_dram_bw(10, 0);
    bench_dram_bw(8, 1);

    bench_dram_mlp();
    bench_sync();

    printf("\n[4] Raw Loopback Transport Ceiling (8-worker kqueue, 30B req + 23B resp = 53B/op, ZERO storage work)\n");
    bench_transport(0,  1,    1, 17100);
    bench_transport(0,  4,   16, 17110);
    bench_transport(0, 10,   64, 17120);
    bench_transport(0, 64,    1, 17140);
    bench_transport(0, 10,  256, 17210);
    bench_transport(0, 10, 1024, 17230);
    bench_transport(0, 10, 4096, 17250);
    bench_transport(1, 10,   64, 0);
    bench_transport(1, 10, 4096, 0);
    return 0;
}
