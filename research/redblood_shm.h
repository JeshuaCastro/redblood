/*
 * redblood_shm.h — Redblood Native Shared-Memory Ring-Buffer Transport SDK
 * Designed for Genesis game engine, AI agents, and local sidecars.
 *
 * STRICT BENCHMARK DISCIPLINE:
 *   This is Redblood Native (zero-syscall POSIX shm_open/mmap SPSC ring buffer).
 *   Its throughput and latency are reported strictly separately from Redis TCP!
 *
 * Architecture:
 *   - Cache-line-aligned (128B for Apple Silicon / 64B-safe x86-64) atomic head/tail
 *   - Bounded power-of-2 ring with explicit backpressure (returns EAGAIN when full)
 *   - Per-client isolated SPSC request & response rings + generation epoch for crash recovery
 */
#ifndef REDBLOOD_SHM_H
#define REDBLOOD_SHM_H

#include <stdatomic.h>
#include <stdint.h>
#include <stddef.h>

#define RB_SHM_MAGIC       0x524253484D343031ULL /* "RBSHM401" */
#define RB_SHM_RING_CAP    4096u                 /* Must be power of 2 */
#define RB_SHM_RING_MASK   (RB_SHM_RING_CAP - 1u)
#define RB_SHM_MAX_KEY     48u
#define RB_SHM_MAX_VAL     64u

#define RB_OP_GET          1u
#define RB_OP_SET          2u
#define RB_OP_DEL          3u
#define RB_OP_SHUTDOWN     255u

#define RB_STATUS_OK       0u
#define RB_STATUS_MISS     1u
#define RB_STATUS_ERR      2u

typedef struct __attribute__((aligned(128))) {
    uint64_t req_id;
    uint64_t key_hash;
    uint16_t klen;
    uint16_t vlen;
    uint8_t  op;
    uint8_t  _pad[3];
    uint8_t  key[RB_SHM_MAX_KEY];
    uint8_t  val[RB_SHM_MAX_VAL];
} RbShmReq;

typedef struct __attribute__((aligned(128))) {
    uint64_t req_id;
    uint16_t vlen;
    uint8_t  status;
    uint8_t  _pad[5];
    uint8_t  val[RB_SHM_MAX_VAL];
} RbShmResp;

typedef struct {
    /* Header cache line: protocol magic, epoch & crash-detection heartbeat */
    __attribute__((aligned(128))) uint64_t magic;
    _Atomic uint64_t server_epoch;
    _Atomic uint64_t client_alive;

    /* Request ring cursors on separate 128B cache lines (zero false sharing!) */
    __attribute__((aligned(128))) _Atomic uint64_t req_head; /* written by client */
    __attribute__((aligned(128))) _Atomic uint64_t req_tail; /* written by server */

    /* Response ring cursors on separate 128B cache lines */
    __attribute__((aligned(128))) _Atomic uint64_t resp_head; /* written by server */
    __attribute__((aligned(128))) _Atomic uint64_t resp_tail; /* written by client */

    RbShmReq  reqs[RB_SHM_RING_CAP];
    RbShmResp resps[RB_SHM_RING_CAP];
} RbShmChannel;

static inline int rb_shm_try_push_req(RbShmChannel *ch, const RbShmReq *r) {
    uint64_t head = atomic_load_explicit(&ch->req_head, memory_order_relaxed);
    uint64_t tail = atomic_load_explicit(&ch->req_tail, memory_order_acquire);
    if (head - tail >= RB_SHM_RING_CAP) return 0; /* Backpressure: ring full */
    ch->reqs[head & RB_SHM_RING_MASK] = *r;
    atomic_store_explicit(&ch->req_head, head + 1u, memory_order_release);
    return 1;
}

static inline int rb_shm_try_pop_resp(RbShmChannel *ch, RbShmResp *out) {
    uint64_t tail = atomic_load_explicit(&ch->resp_tail, memory_order_relaxed);
    uint64_t head = atomic_load_explicit(&ch->resp_head, memory_order_acquire);
    if (tail == head) return 0;
    *out = ch->resps[tail & RB_SHM_RING_MASK];
    atomic_store_explicit(&ch->resp_tail, tail + 1u, memory_order_release);
    return 1;
}

#endif /* REDBLOOD_SHM_H */
