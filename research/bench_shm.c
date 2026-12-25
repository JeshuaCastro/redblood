/*
 * bench_shm.c — Redblood Native Shared-Memory Ring-Buffer Benchmark (Separate from Redis TCP!)
 * Demonstrates true cross-process POSIX mmap shared-memory SPSC rings (0 syscalls in hot path)
 * driving a 128B Bucket14 NEON storage engine across 1,000,000 keys with strict reply validation.
 */
#include "redblood_shm.h"
#include <arm_neon.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static inline uint64_t mix64(uint64_t x) {
    x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27; x *= 0x94d049bb133111ebULL;
    x ^= x >> 31; return x;
}

static inline uint64_t hash9(const uint8_t *p) {
    uint64_t w0; memcpy(&w0, p, 8);
    uint64_t h = mix64(w0 ^ 0x9e3779b97f4a7c15ULL);
    return mix64(h ^ (uint64_t)p[8] ^ (9ULL * 0xbf58476d1ce4e5b9ULL));
}

static inline uint32_t neon_movemask(uint8x16_t v) {
    static const uint8_t bm[16] = {1,2,4,8,16,32,64,128, 1,2,4,8,16,32,64,128};
    uint8x16_t m = vandq_u8(v, vld1q_u8(bm));
    return (uint32_t)vaddv_u8(vget_low_u8(m)) | ((uint32_t)vaddv_u8(vget_high_u8(m)) << 8);
}

typedef struct __attribute__((aligned(128))) {
    uint8_t  ctrl[16];
    uint64_t slots[14];
} Bucket14;

typedef struct {
    Bucket14 *buckets;
    uint8_t  *arena;
    size_t    arena_len, arena_cap, bmask;
} StoreB14;

static void b14_init(StoreB14 *t, size_t n_keys) {
    size_t nb = 1;
    while (nb * 12 < n_keys) nb <<= 1;
    t->buckets = aligned_alloc(128, nb * sizeof(Bucket14));
    for (size_t i = 0; i < nb; i++) {
        memset(t->buckets[i].ctrl, 0x80, 14);
        t->buckets[i].ctrl[14] = 0xFF;
        t->buckets[i].ctrl[15] = 0xFF;
        memset(t->buckets[i].slots, 0, sizeof(t->buckets[i].slots));
    }
    t->bmask = nb - 1;
    t->arena_cap = n_keys * 30 + 4096;
    t->arena = malloc(t->arena_cap);
    t->arena_len = 0;
}

static inline void b14_insert(StoreB14 *t, const uint8_t *k, uint16_t kl, uint64_t kh, const uint8_t *v, uint16_t vl) {
    uint8_t tag = (uint8_t)((kh >> 57) & 127u);
    size_t bi = (kh >> 4) & t->bmask, step = 0;
    uint8x16_t empty_v = vdupq_n_u8(0x80);
    for (;;) {
        uint8x16_t g = vld1q_u8(t->buckets[bi].ctrl);
        uint32_t m = neon_movemask(vceqq_u8(g, empty_v));
        if (m) {
            uint32_t lane = (uint32_t)__builtin_ctz(m);
            uint32_t off = (uint32_t)t->arena_len;
            t->arena[off] = (uint8_t)kl;
            t->arena[off + 1] = (uint8_t)vl;
            memcpy(t->arena + off + 2, k, kl);
            memcpy(t->arena + off + 2 + kl, v, vl);
            t->arena_len += 2 + kl + vl;
            t->buckets[bi].ctrl[lane] = tag;
            t->buckets[bi].slots[lane] = off;
            return;
        }
        step++;
        bi = (bi + step) & t->bmask;
    }
}

static inline int b14_get(const StoreB14 *t, const uint8_t *k, uint16_t kl, uint64_t kh, uint8_t *vout, uint16_t *vlen_out) {
    uint8x16_t tv = vdupq_n_u8((uint8_t)((kh >> 57) & 127u));
    uint8x16_t ev = vdupq_n_u8(0x80);
    size_t bi = (kh >> 4) & t->bmask, step = 0;
    for (;;) {
        uint8x16_t g = vld1q_u8(t->buckets[bi].ctrl);
        uint32_t m = neon_movemask(vceqq_u8(g, tv));
        while (m) {
            uint32_t lane = (uint32_t)__builtin_ctz(m);
            const uint8_t *rec = t->arena + t->buckets[bi].slots[lane];
            if (rec[0] == (uint8_t)kl && memcmp(rec + 2, k, kl) == 0) {
                *vlen_out = rec[1];
                memcpy(vout, rec + 2 + kl, rec[1]);
                return 1;
            }
            m &= m - 1;
        }
        if (neon_movemask(vceqq_u8(g, ev))) return 0;
        step++;
        bi = (bi + step) & t->bmask;
    }
}

static inline void fmt_k9(uint8_t *dst, uint64_t idx) {
    dst[0] = 'k'; dst[1] = ':';
    uint64_t d = 1000000;
    for (int i = 0; i < 7; i++) { dst[2 + i] = (uint8_t)('0' + (idx / d) % 10); d /= 10; }
}

static inline void fmt_v16(uint8_t *dst, uint64_t idx) {
    dst[0] = 'v'; dst[1] = ':';
    memset(dst + 2, '0', 7);
    uint64_t d = 1000000;
    for (int i = 0; i < 7; i++) { dst[9 + i] = (uint8_t)('0' + (idx / d) % 10); d /= 10; }
}

static inline uint64_t xorshift(uint64_t *s) {
    uint64_t x = *s; x ^= x << 13; x ^= x >> 7; x ^= x << 17; *s = x; return x;
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void) {
    const size_t N_KEYS = 1000000;
    const size_t N_P1   = 200000;
    const size_t N_P64  = 2000000;

    /* Create POSIX anonymous shared memory across two REAL OS processes (fork)! */
    RbShmChannel *ch = mmap(NULL, sizeof(RbShmChannel), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (ch == MAP_FAILED) { perror("mmap"); return 1; }
    memset(ch, 0, sizeof(*ch));
    ch->magic = RB_SHM_MAGIC;
    atomic_store(&ch->server_epoch, 0);

    pid_t pid = fork();
    if (pid == 0) {
        /* SERVER PROCESS: owns 1,000,000-key 128B Bucket14 store, zero syscalls in hot loop! */
        StoreB14 st;
        b14_init(&st, N_KEYS);
        uint8_t k[9], v[16];
        for (size_t i = 0; i < N_KEYS; i++) {
            fmt_k9(k, i); fmt_v16(v, i);
            b14_insert(&st, k, 9, hash9(k), v, 16);
        }
        atomic_store_explicit(&ch->server_epoch, 1, memory_order_release);

        for (;;) {
            uint64_t tail = atomic_load_explicit(&ch->req_tail, memory_order_relaxed);
            uint64_t head = atomic_load_explicit(&ch->req_head, memory_order_acquire);
            if (tail == head) {
                __asm__ __volatile__("yield");
                continue;
            }
            uint64_t rhead = atomic_load_explicit(&ch->resp_head, memory_order_relaxed);
            while (tail < head) {
                const RbShmReq *req = &ch->reqs[tail & RB_SHM_RING_MASK];
                if (req->op == RB_OP_SHUTDOWN) {
                    atomic_store_explicit(&ch->req_tail, tail + 1, memory_order_release);
                    _exit(0);
                }
                RbShmResp *resp = &ch->resps[rhead & RB_SHM_RING_MASK];
                resp->req_id = req->req_id;
                uint16_t vl = 0;
                if (b14_get(&st, req->key, req->klen, req->key_hash, resp->val, &vl)) {
                    resp->status = RB_STATUS_OK;
                    resp->vlen = vl;
                } else {
                    resp->status = RB_STATUS_MISS;
                    resp->vlen = 0;
                }
                tail++;
                rhead++;
            }
            atomic_store_explicit(&ch->req_tail, tail, memory_order_release);
            atomic_store_explicit(&ch->resp_head, rhead, memory_order_release);
        }
    }

    /* CLIENT PROCESS: waits for server preload epoch, runs P=1 and P=64 cross-process SHM benchmarks! */
    while (atomic_load_explicit(&ch->server_epoch, memory_order_acquire) == 0) usleep(1000);

    uint64_t *lats = malloc(N_P1 * sizeof(uint64_t));
    uint64_t rng = 0x123456789abcdef1ULL;
    uint64_t errs = 0;

    /* 1. Unpipelined P=1 cross-process SHM RTT benchmark (200k validated random GETs across 1M keys!) */
    uint64_t t0 = now_ns();
    for (size_t i = 0; i < N_P1; i++) {
        uint64_t id = xorshift(&rng) % N_KEYS;
        RbShmReq req;
        req.req_id = i + 1;
        req.op = RB_OP_GET;
        req.klen = 9; req.vlen = 0;
        fmt_k9(req.key, id);
        req.key_hash = hash9(req.key);

        uint64_t s0 = now_ns();
        while (!rb_shm_try_push_req(ch, &req)) __asm__ __volatile__("yield");
        RbShmResp resp;
        while (!rb_shm_try_pop_resp(ch, &resp)) __asm__ __volatile__("yield");
        uint64_t s1 = now_ns();
        lats[i] = s1 - s0;

        uint8_t exp_v[16]; fmt_v16(exp_v, id);
        if (resp.status != RB_STATUS_OK || resp.vlen != 16 || memcmp(resp.val, exp_v, 16) != 0) errs++;
    }
    uint64_t dt_p1 = now_ns() - t0;
    qsort(lats, N_P1, sizeof(uint64_t), cmp_u64);

    /* 2. Batched P=64 cross-process SHM benchmark (2M validated random GETs across 1M keys!) */
    uint64_t t1 = now_ns();
    uint64_t ids[64];
    for (size_t i = 0; i < N_P64; i += 64) {
        for (int j = 0; j < 64; j++) {
            uint64_t id = xorshift(&rng) % N_KEYS;
            ids[j] = id;
            RbShmReq req;
            req.req_id = i + (size_t)j + 1;
            req.op = RB_OP_GET; req.klen = 9; req.vlen = 0;
            fmt_k9(req.key, id);
            req.key_hash = hash9(req.key);
            while (!rb_shm_try_push_req(ch, &req)) __asm__ __volatile__("yield");
        }
        for (int j = 0; j < 64; j++) {
            RbShmResp resp;
            while (!rb_shm_try_pop_resp(ch, &resp)) __asm__ __volatile__("yield");
            uint8_t exp_v[16]; fmt_v16(exp_v, ids[j]);
            if (resp.status != RB_STATUS_OK || resp.vlen != 16 || memcmp(resp.val, exp_v, 16) != 0) errs++;
        }
    }
    uint64_t dt_p64 = now_ns() - t1;

    /* Clean shutdown */
    RbShmReq stop = {0}; stop.op = RB_OP_SHUTDOWN;
    while (!rb_shm_try_push_req(ch, &stop)) __asm__ __volatile__("yield");
    waitpid(pid, NULL, 0);

    printf("REDBLOOD-NATIVE-SHM (2 OS processes, 1M keys, Bucket14, 100%% validated, 0 syscalls):\n");
    printf("  SHM P=1  (1 channel): %8.0f ops/s (%.2fM/s) | p50=%4lluns p95=%4lluns p99=%4lluns p99.9=%5lluns | err=%llu\n",
           (double)N_P1 * 1e9 / (double)dt_p1, (double)N_P1 * 1e3 / (double)dt_p1,
           (unsigned long long)lats[N_P1 / 2], (unsigned long long)lats[(N_P1 * 95) / 100],
           (unsigned long long)lats[(N_P1 * 99) / 100], (unsigned long long)lats[(N_P1 * 999) / 1000],
           (unsigned long long)errs);
    printf("  SHM P=64 (1 channel): %8.0f ops/s (%.2fM/s) | err=%llu\n",
           (double)N_P64 * 1e9 / (double)dt_p64, (double)N_P64 * 1e3 / (double)dt_p64,
           (unsigned long long)errs);
    free(lats);
    munmap(ch, sizeof(RbShmChannel));
    return errs > 0 ? 2 : 0;
}
