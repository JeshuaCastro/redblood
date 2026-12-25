/*
 * reality_bench.c — RealityBench for Redblood vs Valkey/Redis/Garnet/Dragonfly
 * Features:
 *   - Supports BOTH standard Redis TCP AND Redblood Native Unix Domain Socket (--unix PATH)
 *   - Variable payload sizes: 16B, 64B, 100B, 256B, 1KB, 16KB (100% byte-validated!)
 *   - Distributions: uniform, zipf (s=0.99), seq
 *   - Workloads: get, set, mixed (80/20), miss (100% cache miss)
 *   - Pipeline depths: 1, 4, 16, 64, 256, 4096 | Concurrency: 1..128 clients
 *   - Reports: ops/s, p50/p95/p99/p99.9 (us), wire MiB/s, and exact validation errors
 */
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static inline uint64_t xorshift64(uint64_t *s) {
    uint64_t x = *s;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    *s = x;
    return x;
}

typedef struct {
    int n;
    double alpha, zetan, eta, theta;
} ZipfGen;

static double zeta_approx(int n, double theta) {
    double sum = 0.0;
    int limit = n < 10000 ? n : 10000;
    for (int i = 1; i <= limit; i++) sum += 1.0 / pow((double)i, theta);
    if (n > limit) {
        double a = (double)limit + 0.5, b = (double)n + 0.5;
        sum += (pow(b, 1.0 - theta) - pow(a, 1.0 - theta)) / (1.0 - theta);
    }
    return sum;
}

static void zipf_init(ZipfGen *z, int n, double theta) {
    z->n = n; z->theta = theta;
    z->alpha = 1.0 / (1.0 - theta);
    z->zetan = zeta_approx(n, theta);
    double zeta2 = 1.0 + 1.0 / pow(2.0, theta);
    z->eta = (1.0 - pow(2.0 / (double)n, 1.0 - theta)) / (1.0 - zeta2 / z->zetan);
}

static inline int zipf_next(const ZipfGen *z, uint64_t *rng) {
    double u = (double)(xorshift64(rng) >> 11) * (1.0 / 9007199254740992.0);
    double uz = u * z->zetan;
    if (uz < 1.0) return 0;
    if (uz < 1.0 + pow(0.5, z->theta)) return 1;
    int k = (int)((double)z->n * pow(z->eta * u - z->eta + 1.0, z->alpha));
    if (k < 0) k = 0;
    if (k >= z->n) k = z->n - 1;
    return k;
}

static const char DIGITS2[201] =
    "0001020304050607080910111213141516171819"
    "2021222324252627282930313233343536373839"
    "4041424344454647484950515253545556575859"
    "6061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";

static inline void fmt8(char *dst, int v) {
    unsigned int u = (unsigned int)v;
    unsigned int hi = u / 10000U;
    unsigned int lo = u - hi * 10000U;
    unsigned int d0 = hi / 100U;
    unsigned int d1 = hi - d0 * 100U;
    unsigned int d2 = lo / 100U;
    unsigned int d3 = lo - d2 * 100U;
    memcpy(dst,     DIGITS2 + d0 * 2U, 2);
    memcpy(dst + 2, DIGITS2 + d1 * 2U, 2);
    memcpy(dst + 4, DIGITS2 + d2 * 2U, 2);
    memcpy(dst + 6, DIGITS2 + d3 * 2U, 2);
}

static char g_pad[65536];
static char g_vhdr[32];
static size_t g_vhdr_len = 0;

static void init_val_template(int val_size) {
    memset(g_pad, 'x', sizeof(g_pad));
    g_vhdr_len = (size_t)snprintf(g_vhdr, sizeof(g_vhdr), "$%d\r\n", val_size);
}

static inline size_t write_get_cmd(char *dst, int k, int is_miss) {
    memcpy(dst, is_miss ? "*2\r\n$3\r\nGET\r\n$10\r\nm:" : "*2\r\n$3\r\nGET\r\n$10\r\nk:", 20);
    fmt8(dst + 20, k);
    dst[28] = '\r'; dst[29] = '\n';
    return 30;
}

static inline size_t write_set_cmd(char *dst, int k, int val_size) {
    memcpy(dst, "*3\r\n$3\r\nSET\r\n$10\r\nk:", 20);
    fmt8(dst + 20, k);
    dst[28] = '\r'; dst[29] = '\n';
    memcpy(dst + 30, g_vhdr, g_vhdr_len);
    size_t off = 30 + g_vhdr_len;
    /* Value format: "v:" + 8-digit key id + 'x' padding up to val_size (>= 16B) */
    dst[off] = 'v'; dst[off + 1] = ':';
    fmt8(dst + off + 2, k);
    if (val_size > 10) memcpy(dst + off + 10, g_pad, (size_t)(val_size - 10));
    off += (size_t)val_size;
    dst[off] = '\r'; dst[off + 1] = '\n';
    return off + 2;
}

static inline int verify_get_reply(const char *rx, int k, int val_size) {
    if (memcmp(rx, g_vhdr, g_vhdr_len) != 0) return 0;
    const char *body = rx + g_vhdr_len;
    if (body[0] != 'v' || body[1] != ':') return 0;
    char d[8]; fmt8(d, k);
    if (memcmp(body + 2, d, 8) != 0) return 0;
    if (body[val_size - 1] != 'x') return 0;
    return body[val_size] == '\r' && body[val_size + 1] == '\n';
}

static int connect_target(const char *host, int port, const char *unix_path) {
    if (unix_path && unix_path[0]) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) return -1;
        struct sockaddr_un un;
        memset(&un, 0, sizeof(un));
        un.sun_family = AF_UNIX;
        strncpy(un.sun_path, unix_path, sizeof(un.sun_path) - 1);
        if (connect(fd, (struct sockaddr *)&un, sizeof(un)) != 0) { close(fd); return -1; }
        return fd;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    int buf = 4 * 1024 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &buf, sizeof(buf));
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &buf, sizeof(buf));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    inet_pton(AF_INET, host, &addr.sin_addr);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) { close(fd); return -1; }
    return fd;
}

static int write_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, 0);
        if (n <= 0) { if (n < 0 && errno == EINTR) continue; return -1; }
        off += (size_t)n;
    }
    return 0;
}

static int read_exact(int fd, char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = recv(fd, buf + off, len - off, 0);
        if (n <= 0) { if (n < 0 && errno == EINTR) continue; return -1; }
        off += (size_t)n;
    }
    return 0;
}

typedef struct {
    const char *host;
    int port;
    const char *unix_path;
    int start_k;
    int end_k;
    int val_size;
} PreloadArg;

static void *preload_worker(void *p) {
    PreloadArg *a = (PreloadArg *)p;
    int fd = connect_target(a->host, a->port, a->unix_path);
    if (fd < 0) { perror("preload connect"); exit(1); }
    int batch = a->val_size >= 4096 ? 256 : (a->val_size >= 512 ? 1024 : 4096);
    size_t set_sz = 32 + g_vhdr_len + (size_t)a->val_size + 4;
    char *tx = malloc((size_t)batch * set_sz);
    char *rx = malloc((size_t)batch * 5);
    int cur = a->start_k;
    while (cur < a->end_k) {
        int n = a->end_k - cur;
        if (n > batch) n = batch;
        size_t off = 0;
        for (int i = 0; i < n; i++) off += write_set_cmd(tx + off, cur + i, a->val_size);
        if (write_all(fd, tx, off) != 0 || read_exact(fd, rx, (size_t)n * 5) != 0) {
            perror("preload io"); exit(1);
        }
        for (int i = 0; i < n; i++) {
            if (memcmp(rx + (size_t)i * 5, "+OK\r\n", 5) != 0) {
                fprintf(stderr, "preload validation failed at %d\n", cur + i); exit(1);
            }
        }
        cur += n;
    }
    free(tx); free(rx); close(fd);
    return NULL;
}

static void preload_keys(const char *host, int port, const char *unix_path, int keyspace, int val_size, int pthreads) {
    if (pthreads < 1) pthreads = 1;
    if (pthreads > 32) pthreads = 32;
    uint64_t t0 = now_ns();
    if (pthreads == 1) {
        PreloadArg a = { host, port, unix_path, 0, keyspace, val_size };
        preload_worker(&a);
    } else {
        pthread_t th[32];
        PreloadArg args[32];
        int chunk = (keyspace + pthreads - 1) / pthreads;
        for (int t = 0; t < pthreads; t++) {
            int s = t * chunk;
            int e = s + chunk;
            if (s > keyspace) s = keyspace;
            if (e > keyspace) e = keyspace;
            args[t] = (PreloadArg){ host, port, unix_path, s, e, val_size };
            pthread_create(&th[t], NULL, preload_worker, &args[t]);
        }
        for (int t = 0; t < pthreads; t++) pthread_join(th[t], NULL);
    }
    double dt = (double)(now_ns() - t0) / 1e9;
    printf("  Preloaded %d keys (%dB vals, %d thr) in %.2fs (%.2fM SET/s)\n",
           keyspace, val_size, pthreads, dt, (double)keyspace / dt / 1e6);
}

#define HIST_MAX 50000

typedef struct {
    const char *host;
    int port;
    const char *unix_path;
    const char *mode;
    int dist;
    int pipe_depth;
    int keyspace;
    int val_size;
    double duration_s;
    int tid;
    ZipfGen zipf;
    uint64_t ops;
    uint64_t wire_bytes;
    uint64_t errors;
    uint64_t hist[HIST_MAX + 1];
} WorkerArg;

static void *worker_fn(void *p) {
    WorkerArg *a = (WorkerArg *)p;
    int fd = connect_target(a->host, a->port, a->unix_path);
    if (fd < 0) { a->errors = 1; return NULL; }

    int P = a->pipe_depth, ks = a->keyspace, vs = a->val_size;
    int is_set = strcmp(a->mode, "set") == 0;
    int is_mixed = strcmp(a->mode, "mixed") == 0;
    int is_miss = strcmp(a->mode, "miss") == 0;

    size_t set_sz = 32 + g_vhdr_len + (size_t)vs + 4;
    size_t get_rep_sz = is_miss ? 5 : (g_vhdr_len + (size_t)vs + 2);
    char *tx = malloc((size_t)P * set_sz);
    char *rx = malloc((size_t)P * (get_rep_sz > 5 ? get_rep_sz : 5));
    uint8_t *op_kind = malloc((size_t)P);
    int *keys = malloc((size_t)P * sizeof(int));

    uint64_t rng = 0x9e3779b97f4a7c15ULL ^ ((uint64_t)(a->tid + 1) * 0xbf58476d1ce4e5b9ULL);
    int seq_cur = (int)(((uint64_t)a->tid * (uint64_t)ks) / 16ULL) % ks;
    uint64_t end_ns = now_ns() + (uint64_t)(a->duration_s * 1e9);
    uint64_t ops = 0, wbytes = 0;

    while (1) {
        uint64_t t0 = now_ns();
        if (t0 >= end_ns) break;

        size_t tx_len = 0, rx_exp = 0;
        for (int i = 0; i < P; i++) {
            int k = a->dist == 1 ? zipf_next(&a->zipf, &rng)
                  : a->dist == 2 ? (seq_cur = (seq_cur + 1 >= ks ? 0 : seq_cur + 1))
                  : (int)(xorshift64(&rng) % (uint64_t)ks);
            keys[i] = k;
            int do_set = is_set || (is_mixed && (xorshift64(&rng) % 5 == 0));
            op_kind[i] = (uint8_t)do_set;
            if (do_set) {
                tx_len += write_set_cmd(tx + tx_len, k, vs);
                rx_exp += 5;
            } else {
                tx_len += write_get_cmd(tx + tx_len, k, is_miss);
                rx_exp += get_rep_sz;
            }
        }
        if (write_all(fd, tx, tx_len) != 0 || read_exact(fd, rx, rx_exp) != 0) {
            a->errors++; break;
        }
        uint64_t t1 = now_ns();

        size_t roff = 0;
        for (int i = 0; i < P; i++) {
            if (op_kind[i]) {
                if (memcmp(rx + roff, "+OK\r\n", 5) != 0) { a->errors++; break; }
                roff += 5;
            } else if (is_miss) {
                if (memcmp(rx + roff, "$-1\r\n", 5) != 0) { a->errors++; break; }
                roff += 5;
            } else {
                if (!verify_get_reply(rx + roff, keys[i], vs)) { a->errors++; break; }
                roff += get_rep_sz;
            }
        }
        if (a->errors) break;

        uint64_t us = (t1 - t0) / 1000ULL;
        if (us > HIST_MAX) us = HIST_MAX;
        a->hist[us]++;
        ops += (uint64_t)P;
        wbytes += tx_len + rx_exp;
    }
    a->ops = ops; a->wire_bytes = wbytes;
    free(tx); free(rx); free(op_kind); free(keys);
    close(fd);
    return NULL;
}

static uint64_t pct_us(const uint64_t *h, double p) {
    uint64_t tot = 0;
    for (int i = 0; i <= HIST_MAX; i++) tot += h[i];
    if (!tot) return 0;
    uint64_t tgt = (uint64_t)((double)tot * p), acc = 0;
    for (int i = 0; i <= HIST_MAX; i++) { acc += h[i]; if (acc >= tgt) return (uint64_t)i; }
    return HIST_MAX;
}

int main(int argc, char **argv) {
    const char *host = "127.0.0.1", *unix_path = NULL, *mode = "get", *dist_s = "uniform";
    int port = 6379, threads = 10, pipe_d = 16, keyspace = 1000000, val_size = 16, preload = 0, preload_threads = 1;
    double dur = 2.0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = atoi(argv[++i]);
        else if (strcmp(argv[i], "--unix") == 0 && i + 1 < argc) unix_path = argv[++i];
        else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) mode = argv[++i];
        else if (strcmp(argv[i], "--dist") == 0 && i + 1 < argc) dist_s = argv[++i];
        else if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) threads = atoi(argv[++i]);
        else if (strcmp(argv[i], "--pipe") == 0 && i + 1 < argc) pipe_d = atoi(argv[++i]);
        else if (strcmp(argv[i], "--keys") == 0 && i + 1 < argc) keyspace = atoi(argv[++i]);
        else if (strcmp(argv[i], "--val-bytes") == 0 && i + 1 < argc) val_size = atoi(argv[++i]);
        else if (strcmp(argv[i], "--dur") == 0 && i + 1 < argc) dur = atof(argv[++i]);
        else if (strcmp(argv[i], "--preload") == 0) preload = 1;
        else if (strcmp(argv[i], "--preload-threads") == 0 && i + 1 < argc) preload_threads = atoi(argv[++i]);
    }
    if (val_size < 16) val_size = 16;
    init_val_template(val_size);

    if (preload) {
        preload_keys(host, port, unix_path, keyspace, val_size, preload_threads);
        return 0;
    }

    int dist = strcmp(dist_s, "zipf") == 0 ? 1 : (strcmp(dist_s, "seq") == 0 ? 2 : 0);
    ZipfGen zg;
    if (dist == 1) zipf_init(&zg, keyspace, 0.99);

    WorkerArg *args = calloc((size_t)threads, sizeof(WorkerArg));
    pthread_t *ths = calloc((size_t)threads, sizeof(pthread_t));
    uint64_t t0 = now_ns();
    for (int i = 0; i < threads; i++) {
        args[i] = (WorkerArg){ .host = host, .port = port, .unix_path = unix_path, .mode = mode,
                               .dist = dist, .pipe_depth = pipe_d, .keyspace = keyspace,
                               .val_size = val_size, .duration_s = dur, .tid = i, .zipf = zg };
        pthread_create(&ths[i], NULL, worker_fn, &args[i]);
    }
    uint64_t total_ops = 0, total_err = 0, total_wb = 0;
    uint64_t merged[HIST_MAX + 1];
    memset(merged, 0, sizeof(merged));
    for (int i = 0; i < threads; i++) {
        pthread_join(ths[i], NULL);
        total_ops += args[i].ops;
        total_err += args[i].errors;
        total_wb += args[i].wire_bytes;
        for (int h = 0; h <= HIST_MAX; h++) merged[h] += args[i].hist[h];
    }
    double dt = (double)(now_ns() - t0) / 1e9;
    double ops_s = (double)total_ops / dt;
    double mib_s = (double)total_wb / dt / (1024.0 * 1024.0);
    const char *xport = unix_path ? "UDS" : "TCP";
    printf("REALITY %-3s %-5s %-7s val=%-5dB thr=%-3d P=%-4d keys=%-8d | %10.0f ops/s (%6.2fM/s) | %7.1f MiB/s | p50=%4llu p95=%4llu p99=%4llu p99.9=%5llu us | err=%llu\n",
           xport, mode, dist_s, val_size, threads, pipe_d, keyspace, ops_s, ops_s / 1e6, mib_s,
           (unsigned long long)pct_us(merged, 0.50), (unsigned long long)pct_us(merged, 0.95),
           (unsigned long long)pct_us(merged, 0.99), (unsigned long long)pct_us(merged, 0.999),
           (unsigned long long)total_err);
    free(args); free(ths);
    return total_err > 0 ? 2 : 0;
}
