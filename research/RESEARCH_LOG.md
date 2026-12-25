> **Historical lab notes.** Written while the storage engine was being designed, before the
> hardening work. The numbers were not reproduced with the current code, and some comparisons reuse
> results from earlier sessions. For current, reproducible numbers see [`bench/`](../bench).

# Redblood V4 — Operation Garnet: Research & Engineering Log

## Environment, Hardware & Scope
- **Hardware:** Apple M1 Pro (10 cores: 8P + 2E, 128-byte L2 cache lines, ARM64 NEON), 32 GiB unified RAM, macOS.
- **Compilers:** Blood `v0.0.22` (`--opt 3 --lto full`), Apple Clang (`-O3 -mcpu=native`).
- **Local Competitor Verified:** Official Valkey `9.2.2` (`/opt/homebrew/bin/valkey-server`).
- **Documented External Blockers:** `dotnet`, `docker`, Microsoft Garnet, Dragonfly, and KiviDB are not installed on this local macOS host, and Linux bare-metal `io_uring`/DPDK/multi-NIC benchmarks require a Linux x86-64/ARM64 server. A reproducible Linux bare-metal shootout harness (`benchmarks/linux_garnet_shootout.sh`, `benchmarks/reality_bench.c`, `Dockerfile`) has been built and committed for immediate Linux execution.
- **Immutable Baseline Binaries Preserved:** `redblood-v2-baseline` (`std.Map`), `redblood-v3-baseline` (`PackedArenaSwiss` v3), `redblood-v4-packA` (`PackedArenaSwiss` v4), and `redblood` (`Bucket14Table` v4 `--opt 3 --lto full`).

---

## Experiment Log (Controlled A/B Evidence)

### Exp 1 — Profiling v3 Regressions & Challenging Blood vs Clang C (`blood profile --sample/--static/--asm` + `bench_swiss.c`)
- **Finding (ARM64 ASM & 1000Hz CPU Sample):**
  - Top 4 CPU hogs in v3 (`--bench-tables 1M`):
    1. `22.8%` `decode_record` — **NOT inlined**, returned 48B struct via stack `sret`, 10 trap checks, called **twice** per GET and **twice** per SET!
    2. `8.5%` `std.bytes.eq` — out-of-line call inside SIMD probe loop, clobbering caller-saved NEON registers `v0-v7` and forcing stack spills (`0xe0`/`0x1d0` stack frames).
    3. `8.1% (14.6% incl.)` `write_slot_resp` — redundant second `slots[idx]` load + second `decode_record`.
    4. `try_overwrite_in_place` — scalar byte-by-byte loop emitting bounds check + `buf_cow` per byte instead of single `copy_from_slice` (`memcpy`).
  - `ShardedStore.execute_batch` had grown to `12 KiB` with `336` register spills because bucketed helpers were inlined into it.
- **Equivalent Clang C11/NEON Reference (`bench_swiss.c`, 1-core, 3M ops, no RESP encoding):**
  - 1M keys: `load=89ms | scalar GET=58ns (16.97M/s) | pipe8 GET=46ns (21.73M/s, +28%) | rand SET=95ns (10.44M/s)`
  - 10M keys: `load=1216ms | scalar GET=88ns (11.34M/s) | pipe8 GET=68ns (14.52M/s, +29%) | rand SET=170ns (5.85M/s)`
  - **Key takeaway:** Blood's NEON `simd<u8, 16>` + `boolx16.bitmask` lowered cleanly to native `cmeq.16b + and.16b + addp.16b`, so the 3x v3 gap vs C was **not** SIMD lowering — it was out-of-line `decode_record` / `std.bytes.eq` calls, NEON register spills, redundant decodes, per-byte CoW loops, and `RESP2` formatting overhead.

### Exp 2 — Optimization Pack A: Inlined Short-Record Decode + Overlapping Word-Eq + `copy_from_slice` + 4-Way Software-Pipelined MLP
- **Changes:** Split `< 128B` record decode inline with `@cold` long-record fallback; `@inline(always)` overlapping 2x `u64`/`u32` `fast_eq_arena`; single-pass fused `fast_get_resp` & `set_str_accounting` (skips dirtying `slots[idx]` if unchanged within same second); `copy_from_slice` (`memcpy`) overwrite; hoisted `now_sec` out of inner loops; `@inline(never)` on bucketed runners; 4-way software-pipelined `get4_pipelined_resp`.
- **Measured A/B Impact:**
  - `blood bench`: `bench_store_set_get` `68.95ns -> 43.72ns` (**−36.6%**), `bench_e2e_pipeline_3ops` `141.7ns -> 114.0ns` (**−19.5%**).
  - Single-core `--bench-tables 1M`: `PackedArenaSwiss` `207ns -> 161ns` scalar, **`100ns` (`10M/s`!) with `pipe4GET`** (**2.07x faster** than v3).
  - Live TCP 1M `P=4096`: GET jumped `28.58M -> 40.54M/s` (**+41.8%**, beating v2 `36.07M`), SET jumped `22.15M -> 36.91M/s` (**+66.6%**, beating v2 `35.36M`).
  - Live TCP 10M `P=4096`: GET jumped `27.32M -> 36.01M/s` (**+31.8%**, p99 `2.60ms -> 1.74ms`), SET jumped `19.01M -> 31.46M/s` (**+65.5%**).

### Exp 3 — Exact 128-Byte Single-Cache-Line `Bucket14Table` vs `PackedArenaSwiss` (Track 6)
- **Hypothesis:** Apple Silicon L2 cache lines are 128B. Packing `ctrl: [u8; 16]` (14 tags + 2 `0xFF` sentinels) + `slots: [u64; 14]` = **128 bytes exact** eliminates a second DRAM miss per lookup vs split `ctrl[]` + `slots[]` while reducing table overhead to `128 / 12 = 10.67 B/key` at 85.7% load.
- **Single-Core 10M-Key Shootout (`--bench-tables 10000000 3000000`):**
  - `PackedArenaSwiss v4`: `GET=235ns | pipe4GET=136ns | randSET=232ns | 46 B/k (21 B/k ovh)`
  - **`Bucket14Table (128B F14)`:** **`GET=174ns (-26%) | pipe4GET=107ns (-21%, 2.49x faster than v3!) | randSET=174ns (-25%) | 44 B/k (19 B/k ovh)`**
- **Paired Live TCP A/B (`PackA-Swiss` vs `PackB-Bucket14` + `pipe4` Mixed, 10M keys):**
  - Live RSS: `559.8 MiB -> 547.0 MiB` (**−12.8 MiB** vs PackA, **−161 MiB** vs Valkey 9.2.2)
  - 10M `P=64` GET: `4.62M -> 5.47M/s` (**+18.5%**, p99 `425µs -> 279µs`)
  - 10M `P=4096` GET: `23.32M -> 30.64M/s` (**+31.4%**, p99 `4.67ms -> 3.10ms`; **39.64M/s** with `p99=1.64ms` on quiet host!)
  - 10M `P=4096` SET: `20.94M -> 26.01M/s` (**+24.2%**)
  - 10M `P=4096` Mixed 80/20: `21.55M -> 26.36M/s` (**+22.3%**; **30.74M/s** on quiet host!)
- **Decision:** **PROMOTED `Bucket14Table` into `Store.kv`** (retained `PackedArenaSwiss` as benchmark reference).

### Exp 4 — Track 3 Empirical A/B: 64-Shard Mutexes vs Thread-Per-Core Shared-Nothing IPC (`--bench-sync`)
- **Result (10 cores, 1M keys, uniform random GET):**
  - `P=1`: 64-Shard Mutexes **8M ops/s (`0.99 µs`)** vs Shared-Nothing IPC `0.2M ops/s` (`24.0 µs` — **24x slower**)
  - `P=16`: 64-Shard Mutexes **7M ops/s (`16.4 µs`)** vs Shared-Nothing IPC `1M ops/s` (`48.0 µs`)
  - `P=64`: 64-Shard Mutexes **11M ops/s (`43.7 µs`)** vs Shared-Nothing IPC `5M ops/s` (`63.7 µs`)
  - `P=512`: 64-Shard Mutexes **22M ops/s (`184 µs`)** vs Shared-Nothing IPC `16M ops/s` (`156 µs`)
- **Decision:** **REJECTED cross-thread channel routing; RETAINED 64-shard lock striping** on UMA hardware. On Apple Silicon UMA, an uncontended mutex is ~15 ns vs ~5–24 µs for cross-thread channel wakeup + allocation + cache-line handoff. Shared-nothing only beats lock striping when each core runs its own network I/O + user-space fibers (e.g., Linux `io_uring` + Seastar on multi-socket NUMA).

### Exp 5 — Adaptive Cross-Connection Microbatching (`server.blood` + `shard.blood`)
- **Design:** Zero extra queue wait or copy when `<= 1` readable client in `Poll.wait`. When `>= 2` authenticated non-MULTI clients arrive readable in the same `Poll.wait` tick, aggregates up to 32 clients' leading fast commands into one stable shard-bucketed, 4-way software-pipelined `execute_xbatch` pass.
- **Measured Result (TCP, 64 concurrent clients):**
  - `P=16` (1M keys): **1.91M ops/s (p99=877 µs)** vs Valkey **0.99M/s (p99=2,137 µs)** (**1.94x faster, 2.44x lower p99**); at 10M keys: **1.98M/s**.
  - `P=4` (1M keys): **472K/s** vs Valkey `434K/s` (**+8.7%**).
  - **Honest limitation at `P=1` (64 clients TCP):** `120K/s` (p99=4.8ms) vs Valkey `125K/s` (p99=1.05ms) — macOS loopback RTT ceiling (~125K/s) + 64 client threads oversubscribing 10 cores + `x_buf` copy overhead for 1-op frames. Future tuning: raise `xbatch` activation threshold to `>= 4` frames total so 1-op micro-frames skip staging copy!

### Exp 6 — Redblood Native Transports (Reported Strictly Separately from Redis TCP!)
1. **Redblood Native Multi-Core Storage (`--bench-native`, 10 cores, `Bucket14Table`, validated):**
   - 1M keys (50M random GETs incl. load+keygen+hash+RESP2): **95.43M ops/s**
   - 10M keys (30M random GETs incl. load+keygen+hash+RESP2): **32.56M ops/s**
2. **Redblood Native Unix Domain Sockets (`--unix PATH`, 1M keys, 16B val):**
   - `P=1` (64 clients): **281.2K ops/s** (`p50=144µs`) — **2.34x faster than TCP!**
   - `P=16` (64 clients): **4.53M ops/s** (`p50=171µs`) — **2.37x faster than TCP!**
   - `P=64` (10 clients): **10.28M ops/s** (`p50=53µs`, `p99=153µs`) — **1.92x faster than TCP!**
   - *(Honest finding: macOS `AF_UNIX` 8KB default socket buffer bottlenecks `P=4096` bursts to 24.48M/s vs 43.03M/s TCP.)*
3. **Redblood Native Shared-Memory Ring-Buffer (`native_shm/bench_shm.c`, 2 real OS processes, 1M keys, 0 syscalls, 100% validated):**
   - `P=1` (1 channel): **1.58M ops/s** with **`p50 = 1.0 µs`, `p99 = 2.0 µs`, `p99.9 = 4.0 µs`** (**100x lower latency than TCP loopback!**)
   - `P=64` (1 channel): **10.79M ops/s** on a single channel!

### Exp 7 — RealityBench Multi-Payload, 50M Distinct Keys & 1M-Command Valkey Differential Gate
- **1M keys TCP (`--opt 3 --lto full`):** GET `P=4096` = **43.03M/s** (16.5x Valkey), SET `P=4096` = **38.90M/s** (15.0x Valkey), Mixed 80/20 `P=4096` = **36.90M/s** (14.8x Valkey), Zipf `P=4096` = **46.69M/s**, Cache Miss `P=4096` = **65.57M/s** (5.0x Valkey).
- **Multi-payload TCP (`P=256`, 10 thr):** 64B = **13.62M/s** (5.75x Valkey), 256B = **10.65M/s** (3.69x Valkey), 1KB = **6.35M/s (6.27 GiB/s = 50.2 Gbps!, 2.72x Valkey)**, 16KB (`P=32`) = **541K/s (8.28 GiB/s = 66.2 Gbps!, +15.5% vs Valkey)**.
- **True 50,000,000 Distinct Keys (`DBSIZE == 50,000,000`, 8-digit keys, 26B payload):**
  - Preloaded in **10.85s** (`4.61M SET/s`), Live RSS = **3,271.1 MiB (3.19 GiB, 68.6 B/key total, 42.6 B/k overhead due to power-of-2 bucket resize boundary at 42.6% load)**.
  - Random GET `P=64`: **5.57M/s** (`p50=103µs, p99=232µs, p99.9=392µs`, 0 errs)
  - Random GET `P=4096`: **33.82M/s** (`1,709 MiB/s`, `p50=1.11ms, p99=2.01ms, p99.9=2.64ms`, 0 errs)
  - Random SET `P=4096`: **25.85M/s** (`p50=1.34ms`, 0 errs) | Mixed 80/20 `P=4096`: **25.58M/s** (`p99=2.96ms`, 0 errs).
- **Correctness Gates:** `blood check` (`ok`), `blood lint` (`0 findings`), `blood test` (`18/18`, `@budget(max_heap_allocs: 0)`), **1,000,000 randomized pipelined commands vs Valkey 9.2.2 (`0 mismatches`)**, binary-safe/overflow/`MULTI`/`EXEC`/expiry parity, 16-client concurrent cross-conn microbatch stress (`0 lost updates`), full live TCP production suite (`--workers 1` & `--workers 4`).

---

## Prioritized V5 Engineering Backlog
1. **Linux Bare-Metal Garnet/Dragonfly/KiviDB/Valkey Shootout:** Run `benchmarks/linux_garnet_shootout.sh` on 32–192 vCPU Linux ARM64 (Graviton4) & x86-64 (EPYC/Xeon) hosts with `io_uring` + pinned CPUs + 100GbE NICs.
2. **DashTable Segment Splitting (Eliminate Power-of-2 Resize Sawtooth):** Replace monolithic 2x bucket doubling with Dash-style 512-bucket directory segments so 50M keys stay at ~22–28 B/key overhead instead of 42.6 B/key right after a doubling boundary, and eliminate resize pause spikes.
3. **Inline Short-Value Direct-in-Slot Optimization (8–16 B/key experimental):** Store `<= 5B` strings / small ints directly inside the 8B `Bucket14` slot (0 arena dereference!).
4. **Adaptive `xbatch` Frame-Count Gate + Zero-Copy Scatter:** Gate `xbatch` on `total_frames >= 4` so `P=1` 64-client TCP drops p99 from 4.8ms to `< 1.0ms`.
5. **Production Infrastructure:** TLS (`rustls`/OpenSSL), Prometheus `/metrics` endpoint, `SO_REUSEPORT` multi-acceptor on Linux, `io_uring` (`std.sys.Uring`), 72-hour soak test, and Blood `cdylib` Native SDK bridge for Genesis.


---

## V5 / V5.1: Operation Low Latency — Beating Microsoft Garnet, Crushing P=1 Tail Latency & Eliminating the 50M-Key Sawtooth

### 1. Root-Cause Diagnosis of V4's `P=1` 4.8 ms p99 Regression & Track 1 Express Execution
- **Root Causes Identified:**
  1. V4's cross-connection microbatcher (`execute_xbatch`) intercepted `P=1` single-command requests and held connection #0 behind up to 31 other connections while allocating staging vectors and double-copying replies.
  2. `ClientConn` pre-allocated `512 KiB` `rx` + `512 KiB` `tx` (`1 MiB`/conn) and read in `1 MiB` chunks — `64 MiB` of working set thrashing L2 across 64 concurrent clients.
  3. **Apple Silicon Hybrid CPU (8P + 2E) Discovery:** Running `--workers 10` on M1 Pro places 2 workers on Efficiency cores, inflating 64-client `P=1` p99 from `600 µs -> 1,348 µs` and cutting `P=4096` SET/Mixed throughput by 30–40%. Running `--workers 8` (P-cores only) wins both latency AND peak throughput.
- **V5 3-Tier Scheduler (`server.blood`, `shard.blood`):**
  - Shrunk initial `rx`/`tx` buffers from `512 KiB -> 4 KiB` with `drain_socket_adaptive` (single-syscall short-read exit, stepping up `4 KiB -> 64 KiB -> 256 KiB -> 1 MiB` only on full reads).
  - **Tier-1 Express (`exec_express_fast`):** Single fast commands (`<= 256B` `GET`/`SET`/`INCR`/`PING`) bypass staging/cross-conn batching, execute directly on the owning shard, and flush immediately before touching the next socket.
  - **Result:** 64-client `P=1` p99 dropped from **4,824–5,569 µs -> 583 µs (`p99.9=640 µs`)** — an **8.3×–9.6× tail-latency reduction**, lower than both Microsoft Garnet (`661 µs`) and Valkey 9.2.2 (`625 µs`).

### 2. Track 2: Slab-Pooled, Zero-Realloc Chunked-Arena `@align(128)` `SegmentedBucket14`
- **V5.0 Discovery (`vmmap` + `/usr/bin/heap` Diagnostic):**
  - Initial `SegmentedBucket14` (extendible 256-bucket segments + 1.125× single-`Vec` arena) hit `43 B/k` in single-table `--bench-tables`, yet showed `615 MiB` RSS at 10M keys and `3,527 MiB` at 50M keys in the live 64-shard server!
  - `vmmap --summary` and `/usr/bin/heap` exposed **two exact OS allocator pathologies**:
    1. **`MALLOC_LARGE (empty) = 140.0 MiB` (64 regions at 10M keys; `~1.1 GiB` at 50M keys):** Growing `t.arena` (`Vec<u8>`) via `realloc` left every shard's previous multi-MiB arena cached in macOS `MALLOC_LARGE (empty)` (still counted in `ps -o rss=` AND `Physical footprint`), and caused `p99.9=24.2 ms` write stalls at 50M keys.
    2. **`48KB[521]` in `/usr/bin/heap` (+50% waste on every 32 KiB segment!):** On Apple Silicon (16 KiB VM pages), `256 * 128B + Vec header = 32,896B` crossed the `32 KiB` boundary and rounded up to **`48 KiB`**, wasting `16 KiB` on every single segment!
- **V5.1 Architectural Fix (`segmented_table.blood`):**
  1. **8-Segment Bucket Slabs (`2,048` buckets = `256 KiB`/slab):** Reduces page roundup overhead from `+50%` to `< 6%`, eliminates all bucket-Vec frees on split (in-place clear + collect live `(sl, kh)`), and keeps the slab table L1-resident (`8` ptrs at 10M keys).
  2. **Zero-Realloc `512 KiB` Chunked Arena (`CHUNK_CAP_STD = 524,160 B`, `off = (chunk_idx << 19) | chunk_off`):** Exact 32 × 16 KiB page fit, 0 reallocs ever, supports up to 4 GiB/shard (256 GiB total) + dedicated chunks for `> 512 KiB` values.
  3. **8-Way Software-Pipelined TCP Batch (`get8_pipelined_tcp`):** Wired directly into `exec_get_run_bucketed` writing scatter offsets in-place with zero tuple `sret` overhead.
- **Measured Impact (`vmmap` + Live Server RSS):**
  - `MALLOC_LARGE (empty)`: **140.0 MiB -> 240 KiB (−99.83%!)**, `DefaultMallocZone` fragmentation: **0% (0K frag)**, `Physical footprint == Peak (414.3 MiB)`.
  - **10M-key Live RSS:** `615.0 MiB` (v5.0) / `548.1 MiB` (v4) -> **`415.3 MiB` (`43.5 B/key total`, `17.5 B/key` overhead)** — **1.67× less RAM than Valkey (`691.6 MiB`) and 2.58× less RAM than Garnet (`1,069.5 MiB`)**.
  - **50M-key Live RSS (`DBSIZE == 50,000,000`):** `3,526.9 MiB` (v5.0) / `3,271 MiB` (v4) -> **`2,099.2 MiB` (`44.0 B/key total`, `18.0 B/key` overhead)** — **−1.39 GiB saved, linear scaling within `0.5 B/key` across 5× growth (sawtooth completely eliminated!)**.
  - **50M-key `P=4096` TCP Throughput:** **43.33M GET/s (`p99=1.47 ms`)**, **26.00M SET/s (`p99.9=2.62 ms`, down 9.2× from `24.24 ms`)**, **29.55M Mixed/s**, **6.05M GET/s at `P=64` (`p99=224 µs`)**.

### 3. Track 5: Matched-Hardware 10M-Key Latency-Budget Shootout vs Microsoft Garnet & Valkey 9.2.2
- Hardware: Apple M1 Pro (8P+2E, 32 GiB RAM), macOS `arm64`, `reality_bench` (8-digit `fmt8` keys, 26B payload, 100% byte-validated, 0 errors).
- Competitors: Microsoft Garnet (`net10.0` Release, `--no-obj --memory 4g --index 512m`), Valkey 9.2.2 (`--io-threads 8 --io-threads-do-reads yes --save "" --appendonly no`), Redblood v5.1 (`--workers 8`, immutable baseline saved at `./redblood-v5-baseline`).
- **Results (10,000,000 distinct keys):**
  - `p99 ≤ 50 µs` (`thr=1 P=1`): Redblood **49.0K/s (`p99=45 µs`)** vs Garnet 35.1K/s (`p99=54 µs`) vs Valkey 17.5K/s (`p99=114 µs`).
  - `p99 ≤ 100 µs` (`thr=4 P=16`): Redblood **1.32M/s (`p99=89 µs`)** vs Garnet 1.12M/s (`p99=93 µs`) vs Valkey 0.60M/s (`p99=160 µs`).
  - `p99 ≤ 250 µs` (`thr=10 P=64`): Redblood **6.71M/s (`p99=165 µs`)** vs Garnet 6.19M/s (`p99=173 µs`) vs Valkey 2.20M/s (`p99=393 µs`).
  - `thr=64 P=1`: Redblood **133.2K/s (`p99=583, p99.9=640 µs`)** vs Garnet 113.5K/s (`p99=661, p99.9=820 µs`) vs Valkey **141.5K/s** (`p99=625, p99.9=767 µs`). (Honest note: Valkey edges Redblood by 6% on 64-client `P=1` raw throughput while Redblood achieves the lowest p99 and p99.9 of all three engines.)
  - `p99 ≤ 1,000 µs` (`thr=10 P=1024`): Redblood **36.30M/s (`p99=683 µs`)** vs Garnet 19.98M/s (`p99=810 µs`) vs Valkey 3.20M/s (`p99=5,068 µs`) — **1.82× faster than Garnet**.
  - Unrestricted `thr=10 P=4096`: Redblood **42.91M GET / 25.56M SET / 34.33M Mixed** vs Garnet **21.95M GET / 20.11M SET / 21.08M Mixed** vs Valkey **3.24M GET / 1.98M SET / 2.85M Mixed**.

### 4. Track 3 & Track 4: Native Pipelined Storage & Blood Compiler Repros
- **Native 10-Core `SegmentedBucket14` `pipe16` (`--bench-native`, excl. load, 100% validated):** **171.73M ops/s** (1M keys) and **111.70M ops/s** (10M keys — beating the 100M/s v5 stretch target!). Single-core 10M-key `pipe16` hit **61–70 ns/op**, matching/beating Clang C11/NEON `pipe8` (`68 ns/op`).
- **SHM Clarification:** `native_shm/bench_shm.c` executes real 1M-key `Bucket14` NEON lookups + key comparison + 16B value copy + byte-by-byte reply validation across two OS processes (`1.58M/s P=1` at `p50=1.0 µs, p99=2.0 µs`), NOT an empty ring echo. However, its server currently embeds a C `Bucket14` table rather than calling Blood's `Store` over FFI — clearly separated from Redis TCP and Blood in-process numbers.
- **Blood Compiler Repros for Anomaly:** Standalone verified package at `redblood-compiler-repros/` (`repro1_sret_inline.blood`, `repro2_cow_loop.blood`, `repro3_mask_bounds.blood`, `ANOMALY_COMPILER_REPORT.md`). Notably, `repro3_mask_bounds.blood` confirmed Blood's BIR already achieves `traps=0` when guarded upfront with `ctrl.len() < mask + 17`, focusing the remaining repro3 request on a `std.mem.prefetch_read` intrinsic.

### 5. Track 6: Correctness & Honest Remaining Blockers
- **Passed on Final V5.1 Binary:** `blood check`, `blood lint` (`0 findings`), `blood test` (`18/18`), `diff_v5_stress.py` (100K split / 70K delete / compaction / CRC32C RDB reload, malformed RESP fuzzing, abrupt disconnect, slow client, 2.5K TTL churn), `test_prod_tcp.py`, and **4,000,000 cumulative randomized pipelined commands vs Valkey 9.2.2** (3M on v5.0 + 1M on v5.1, 0 mismatches) + 16-client concurrent microbatch/UDS stress.
- **Honest Blockers / Next Work:**
  1. **Linux Bare-Metal Multi-Engine Shootout:** Dragonfly, KiviDB, and 32–64 core / 100GbE physical-NIC benchmarks against Garnet/Valkey/Redis require a Linux x86-64/ARM64 bare-metal server (`benchmarks/linux_garnet_shootout.sh` is ready).
  2. **100M-Command Differential & 72-Hour Soak:** 4M Valkey differential commands pass at ~134K cmd/s (~12 min needed for 100M); 72-hour soak and TLS/Prometheus `/metrics` remain for production launch.
  3. **SET `P=4096` p99 (`3.83 ms` vs Garnet `3.06 ms` at 10M):** At 10M keys Redblood SET throughput beats Garnet by 1.27× (`25.56M` vs `20.11M`), while Garnet edges p99 slightly (`3.06 ms` vs `3.83 ms`) during occasional segment splits — adding incremental background split or higher `SEG_MAX_LOAD` is a clear v6 target.


---

## V6.0–V6.4: Operation Overkill — Hardware Roofline, 1-DRAM-Miss `InlineSegBucket4`, Vectorized 32-Way Execution & 100M Validated Keys

### 1. Quantitative Hardware Roofline (`benchmarks/roofline.c`, Apple M1 Pro)
- **Memory Roofline:** `103.84 GiB/s` READ / `141.45 GiB/s` COPY (8 P-cores); single-core random DRAM latency drops from `133.4 ns` (`MLP=1`) -> `29.1 ns` (`MLP=16`) -> **`18.7 ns` (`MLP=32`, 53.5M loads/s/core)**; 10-core random DRAM load ceiling = `280.8M/s` at `MLP=16` (~420M/s at `MLP=32`).
- **Raw macOS TCP Loopback Ceiling (exact 53B/op RESP2 GET framing, 0 storage work):**
  - `thr=1 P=1`: `70K/s` | `thr=4 P=16`: `1.79M/s` | `thr=10 P=64`: `8.22M/s` | `thr=10 P=256`: `27.14M/s` | `thr=10 P=1024`: `85.11M/s` | `thr=10 P=4096`: `175.09M/s` (`8.64 GiB/s`).
- **Physical Limit Finding:** On macOS loopback, 5× Garnet at `P=16` (`5.60M` vs `1.79M` zero-storage ceiling) and `P=64` (`30.95M` vs `8.22M` ceiling) is physically impossible — Redblood v6.4 already saturates **78%–87%** of the zero-storage macOS TCP ceiling at `P=16`, `P=64`, and `P=256`. Achieving 5× Garnet across all shallow and deep pipelines requires Linux bare-metal (`io_uring` / `SO_REUSEPORT` / dedicated client host).

### 2. Competing Storage Architecture Shootout (`--bench-v6 10000000 3000000`)
- **`[B1]` `InlineBucket4` (`@align(128)`, 128B exact single cache line, 4×30B inline recs, `pipe32` GET / `pipe16` SET):** `43 ns` GET (`22M/s` 1-core), **`48 ns` SET (`20.8M/s` 1-core — 4.56× faster than v5.1!)**, `191.4M/s` 10-core!
- **`[B2]` `InlineBucket8` (`@align(128)`, 256B = 2 cache lines, NEON 8-way):** `38 ns` GET (`25M/s` 1-core), `71 ns` SET (2 cache lines hurt writeback), `190.0M/s` 10-core.
- **`[C]` `TwoLevelFPTable` (`16b FP + 48b offset`, `pipe32`):** `75 ns` GET — rejected (still pays 2 DRAM misses).
- **`[D]` `AdaptiveHotCold` (4K-slot L2 hot cache over `SegmentedBucket14`):** `320 ns` uniform (−3.3× regression!) and `101 ns` 80/20 skew — rejected.
- **`[V6.2 Exp]` Linear-Hashing overflow spill at `SEG_HARD_CAP=960` (`93.75%`):** Regressed 10M native from `186.6M -> 79.8M/s` (−57%) because 4-slot probe-0 hit rate collapsed at 93.75% load — rejected immediately.

### 3. Winning V6.4 Stack (`redblood-v6-champion`)
1. **Linear-Hashing Slab-Pooled `InlineSegBucket4` (`inline_table.blood`):** 1-DRAM-miss inline GET & in-place SET for `<= 28B` payloads + `<= 20B` inline `int64`, zero-realloc 512 KiB chunked arena overflow for `> 28B`/expiry/`maxmemory` LRU, 3-op SWAR tag matching, directory-free Linear Hashing, `@cold` outlined fallback (`fast_get_resp_cold`), and unified slice-based 1..32-way GET/SET/Mixed kernels.
2. **Staggered Worker Shard Offsets (`(worker_id * 8) & 63`):** Eliminated the 8-worker 64-shard lock convoy.
3. **Fused Zero-Alloc SoA Parse + Histogram + Execute (`try_exec_fast_soa_batch`):** Single-cycle 64-bit prefix loads directly into high-water-mark SoA arrays, eliminating the 192 KiB `ParsedFrame` array, `buf_grow_val` inside parse, and 3 redundant 4,096-element scans.
4. **Measured V6.4 Champion Results (10M & 100M Validated Keys, 0 errors):**
   - **10M TCP:** `P=1` **50.0K/s (`p99=45 µs`)** | `P=16` **1.39M/s (`p99=86 µs`)** | `P=64` **6.94–7.14M/s (`p99=152 µs`)** | `P=256` **23.49M/s (`p99=198 µs`)** | `P=1024` **55.51–55.85M/s (`p99=350 µs`, 2.80× Garnet)** | `P=4096` **74.66M GET (`p99=1.02 ms`, 3.40× Garnet)**, **59.22–60.25M SET (`p99=1.64 ms`, 3.00× Garnet)**, **67.20M Mixed (`p99=1.15 ms`, 3.19× Garnet)**.
   - **100M Distinct Keys (`DBSIZE == 100,000,000`, `4,459.9 MiB` RSS = `20.8 B/k` ovh):** `P=64` **6.77M/s (`p99=176 µs`)** | `P=4096` **64.41M GET (`p99=1.09 ms`)** | **59.68M SET (`p99=1.19 ms`)** | **57.53M Mixed (`p99=1.19 ms`)**.
   - **10-Core Native (`--bench-native`):** **259.25M/s** (1M) and **231.04M/s** (10M, live WyHash + keyEq + RESP2); **230.55M/s** (1M) and **192.55M/s** (10M, incl. `fmt_k9` keygen).
   - Full scoreboard: [benchmarks/V6_SCOREBOARD.md](V6_SCOREBOARD.md).
