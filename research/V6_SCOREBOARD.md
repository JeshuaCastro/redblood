> **Historical lab notes.** Written while the storage engine was being designed, before the
> hardening work. The numbers were not reproduced with the current code, and some comparisons reuse
> results from earlier sessions. For current, reproducible numbers see [`bench/`](../bench).

# Redblood V6 — Operation Overkill Engineering Scoreboard

**Hardware:** Apple M1 Pro (8 Performance + 2 Efficiency cores, 128B L2 cache lines, 32 GiB unified RAM), macOS `arm64`.
**Compiler:** Blood `v0.0.22` (`blood build --opt 3 --lto full`), Clang `-O3 -mcpu=apple-m1`.
**Competitors (Identical Hardware, Cache-Only, 100% Byte-Validated Responses, `err=0`):**
- **Microsoft Garnet** (`net10.0` Release, `--no-obj --memory 4g --index 512m`)
- **Valkey 9.2.2** (`--io-threads 8 --io-threads-do-reads yes --save "" --appendonly no`)
- **Redblood v6.4 Champion** (`./redblood-v6-champion`, `--workers 8`, 0 `unsafe`, 0 lint findings, 18/18 tests)

---

## 1. Quantitative Hardware Roofline Model ([roofline.c](roofline.c))

| Physical Hardware Metric | Measured Value | Significance for Redblood V6 |
| :--- | :---: | :--- |
| **Sustained DRAM Read (1 / 8 / 10 cores)** | `49.49` / `103.84` / `106.47 GiB/s` | Sequential bandwidth ceiling |
| **Sustained DRAM Copy (8 cores)** | `141.45 GiB/s` | Copy bandwidth ceiling |
| **Random DRAM Pointer-Chase (512 MiB, 1-core `MLP=1`)** | `133.38 ns/load` (`7.50M/s`) | Single dependent miss latency |
| **1-Core MLP Curve (`MLP=4 / 8 / 16 / 24 / 32`)** | `50.8` / `38.4` / `29.1` / `25.8` / **`18.7 ns/load`** | Firestorm ROB scales all the way to **`MLP=32` (53.5M loads/s/core)** |
| **10-Core Random DRAM Loads (`MLP=16`)** | `280.79 M loads/s` (`33.47 GiB/s`) | 2-load storage ceiling = `140M/s`; 1-load inline ceiling = `280M–420M/s` |
| **2-Core Atomic Bounce / 8-Core 64-Shard Mutex** | `69.69 ns` / `63.73M locks/s` (`15.69 ns/lock`) | 64-shard mutex striping scales cleanly once lock convoy is removed |
| **Raw macOS TCP Loopback Ceiling (`53B/op` exact GET framing, 0 storage work)** | | |
| — `thr=1  P=1` | **`0.07M/s`** | Redblood v6.4 = `0.050M/s` (**71.4% of raw TCP ceiling**) |
| — `thr=4  P=16` | **`1.79M/s`** | Redblood v6.4 = `1.39M/s` (**77.5% of raw TCP ceiling**; 5× Garnet = `5.60M` is physically impossible on macOS loopback) |
| — `thr=10 P=64` | **`8.22M/s`** | Redblood v6.4 = `6.94–7.14M/s` (**84.4–86.9% of raw TCP ceiling**; 5× Garnet = `30.95M` requires Linux/multi-NIC) |
| — `thr=10 P=256` | **`27.14M/s`** | Redblood v6.4 = `23.49M/s` (**86.5% of raw TCP ceiling**) |
| — `thr=10 P=1024` | **`85.11M/s`** | Redblood v6.4 = `55.51–55.85M/s` (**65.6% of raw TCP ceiling**) |
| — `thr=10 P=4096` | **`175.09M/s` (`8.64 GiB/s`)** | Combined 10-core roofline w/ co-located 10-thread client ≈ `~85–95M/s`; Redblood v6.4 = **`74.66M/s`** (**~80% of co-located roofline**) |

---

## 2. Leaderboard #1: Standard Redis TCP (10,000,000 Distinct Keys, 26B Payload)

| Workload | Valkey 9.2.2 | Microsoft Garnet | Redblood v5.1 | **Redblood v6.4** | **v6.4 vs Garnet** | **v6.4 vs v5.1** |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **`thr=1 P=1` GET (`p99 ≤ 50 µs`)** | 17.5K (`114 µs`) | 35.1K (`54 µs`) | 49.0K (`45 µs`) | **50.0K (`p50=19, p99=45, p99.9=78 µs`)** | **1.43× faster** | +2.1% |
| **`thr=4 P=16` GET (`p99 ≤ 100 µs`)** | 0.60M (`160 µs`) | 1.12M (`93 µs`) | 1.32M (`89 µs`) | **1.39M (`p50=45, p99=86, p99.9=109 µs`)** | **1.24× faster** | +5.3% |
| **`thr=10 P=64` GET (`p99 ≤ 200 µs`)** | 2.20M (`393 µs`) | 6.19M (`173 µs`) | 6.71M (`165 µs`) | **6.94–7.14M (`p50=85–88, p99=152 µs`)** | **1.15× faster** | +6.4% |
| **`thr=64 P=1` GET (Unpipelined)** | **141.5K** (`625 µs`) | 113.5K (`661 µs`) | 133.2K (`583 µs`) | **133.0K (`p99=579, p99.9=630 µs`)** | **1.17× faster, lowest p99/p99.9** | Lower p99.9 |
| **`thr=10 P=256` GET (`p99 ≤ 200 µs`)** | 3.16M (`1,280 µs`) | 14.46M (`287 µs`) | 17.89M (`274 µs`) | **23.49M (`p50=99, p99=198, p99.9=253 µs`)** | **1.62× faster, 1.45× lower p99** | **+31.3%** |
| **`thr=10 P=1024` GET (`p99 ≤ 400 µs`)** | 3.20M (`5,068 µs`) | 19.98M (`810 µs`) | 36.30M (`683 µs`) | **55.51–55.85M (`p50=160, p99=350–354 µs`)** | **2.80× faster, 2.31× lower p99** | **+53.9%** |
| **`thr=10 P=4096` GET** | 3.24M (`22.4 ms`) | 21.95M (`2.88 ms`) | 42.91M (`1.81 ms`) | **74.66M (`p50=487 µs, p99=1.02 ms`, `3.77 GiB/s`)** | **3.40× faster, 2.82× lower p99** | **+74.0%** |
| **`thr=10 P=4096` SET** | 1.98M (`22.3 ms`) | 20.11M (`3.06 ms`) | 25.56M (`3.83 ms`) | **59.22–60.25M (`p50=596 µs, p99=1.64–1.69 ms`)** | **3.00× faster, 1.87× lower p99** | **+135.7%** |
| **`thr=10 P=4096` Mixed 80/20** | 2.85M (`15.5 ms`) | 21.08M (`2.93 ms`) | 34.33M (`1.88 ms`) | **67.20M (`p50=552 µs, p99=1.15 ms, p99.9=1.39 ms`)** | **3.19× faster, 2.55× lower p99** | **+95.7%** |

---

## 3. Leaderboard #2: Large-Dataset Scale (50M & 100M Validated Distinct Keys, TCP)

| Dataset (`DBSIZE` verified) | Live RSS (`ps -o rss=`) | `P=64` GET | `P=4096` GET | `P=4096` SET | `P=4096` Mixed 80/20 |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **50,000,000 keys** (v6.1) | **2,193.5 MiB (`20.0 B/k` ovh)** | — | **60.50M/s (`p99=1.11 ms`)** | **52.23M/s (`p99=1.72 ms`)** | **55.50M/s (`p99=1.21 ms`)** |
| **100,000,000 keys** (v6.4) | **4,459.9 MiB (`20.8 B/k` ovh)** | **6.77M/s (`p99=176 µs`)** | **64.41M/s (`p99=1.09 ms`)** | **59.68M/s (`p99=1.19 ms`)** | **57.53M/s (`p99=1.19 ms`)** |

---

## 4. Leaderboard #3: Native Storage & Alternate Transports (Strictly Separate from TCP)

| Engine / Transport (100% Validated) | Dataset | Throughput | Latency / Notes |
| :--- | :---: | :---: | :--- |
| **In-Process 10-Core `InlineSegBucket4` `pipe32` (live WyHash + keyEq + RESP2, pre-gen keys)** | 1M / 10M keys | **259.25M/s** / **231.04M/s** | 1-core 10M = `38–43 ns/op` (beats Clang C `68 ns`) |
| **In-Process 10-Core `InlineSegBucket4` `pipe32` (incl. `fmt_k9` div/mod keygen)** | 1M / 10M keys | **230.55M/s** / **192.55M/s** | +72% over v5.1 at 10M keys |
| **Redblood Native UDS (`--unix`)** | 1M keys | `281K/s` (`P=1`), `4.53M/s` (`P=16`), `10.28M/s` (`P=64`) | `p50 = 144 / 171 / 53 µs` |
| **Redblood Native SHM Ring (`native_shm/bench_shm`, C `Bucket14`)** | 1M keys | `1.58M/s` (`P=1`), `10.79M/s` (`P=64`) | `p50=1.0 µs, p99=2.0 µs` (`P=1`) |

---

## 5. V6 Iteration Progression & Rejected Hypotheses Log

| Iteration | Key Architectural Change | 10M `P=4096` GET / SET / Mixed | 10M Native | Verdict |
| :--- | :--- | :---: | :---: | :--- |
| **v5.1** | Slab-pooled chunked `SegmentedBucket14` + 3-Tier Express | `42.91M` / `25.56M` / `34.33M` | `111.7M/s` | Baseline champion (415 MiB @10M, 2,099 MiB @50M) |
| **v6.0** | `InlineSegBucket4` (128B single cache line) + 16-way GET/SET + `u64` prefix | `53.48M` / `48.91M` / `39.86M` | `193.5M/s` | **KEPT** (+25% GET, +91% SET, beats Garnet SET p99) |
| **v6.1** | Linear Hashing + 32-way GET/SET + 16-way Mixed + `scan_fast_get_set_run` + `write_spare` scatter | `69.34M` / `55.90M` / `59.97M` | `186.6M/s` | **KEPT** (+30% GET, +50% Mixed, `P=1024` 50M/s) |
| **v6.2 (exp)** | Linear Hashing + `SEG_HARD_CAP=960` overflow spill to `SegmentedBucket14` | — | `79.8M/s` (**−57%**) | **REJECTED**: 93.75% load collapsed 4-slot probe-0 hit rate from ~90% to ~52% |
| **v6.2b** | Outlined `@cold fast_get_resp_cold` + unified slice 1..32-way GET/SET/Mixed (no overflow spill) | `67.38M` / `57.73M` / `62.94M` | `193.6M/s` | **KEPT** (`P=256` 23.4M, `P=1024` 53.9M, Mixed 62.9M) |
| **v6.3** | Staggered worker shard offsets (kills 8-worker lock convoy) + zero-copy SoA slices + high-water scratch | `72.81M` / `60.25M` / `66.45M` | `193.6M/s` | **KEPT** (+8% GET, +4.4% SET, +5.6% Mixed) |
| **v6.4** | Fused zero-alloc SoA parse + histogram + execute (`try_exec_fast_soa_batch`) | **`74.66M` / `59.22M` / `67.20M`** | **`231.0M/s`** | **V6 CHAMPION** (`redblood-v6-champion`, 100M keys validated!) |
| **Arch [C]** | `TwoLevelFPTable` (16-bit FP + 48-bit arena offset, `pipe32`) | — (`75 ns` 1-core) | — | **REJECTED**: still 2 DRAM misses vs `InlineBucket4` `43 ns` / `InlineBucket8` `38 ns` |
| **Arch [D]** | `AdaptiveHotCold` (4K-slot L2 hot cache over `SegmentedBucket14`) | — (`320 ns` unif, `101 ns` skew) | — | **REJECTED**: regresses uniform 3.3× and still loses skew to `InlineBucket4` |
