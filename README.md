# Redblood

[![Test](https://github.com/JeshuaCastro/redblood/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/JeshuaCastro/redblood/actions/workflows/test.yml)

A Redis-compatible in-memory server written from scratch in [Blood](https://github.com/anomalyco/blood). It speaks RESP2, runs one event loop per core over 64 lock-striped shards, and can persist to an append-only log or a snapshot. There is no garbage collector, no `std.Unsafe`, and no dependency outside Blood's standard library.

[![Red neon letters spelling REDBLOOD, reflected in a pool of blood](film/poster.jpg)](https://github.com/JeshuaCastro/redblood/releases/download/film-v1/redblood-benchmark-film.mp4)

**[Watch the benchmarks as a 47-second film](https://github.com/JeshuaCastro/redblood/releases/tag/film-v1)**, rendered by a program written in Blood. Its source is in [`film/`](film).

> [!WARNING]
> **Pre-alpha. Use it only for experiments on a machine or network you trust.**
> Blood itself is young, and this server is younger. It has no TLS, and Blood's own TLS and crypto have not been audited. `--requirepass` compares a plaintext password sent over a plaintext connection. The on-disk formats may change without notice. Don't keep your only copy of anything in it.

## Build and run

Redblood is pinned to **Blood 0.0.22** (`toolchain` in [`package.blood`](package.blood)). Developed on macOS on Apple silicon. CI builds and tests it on Linux, x86-64 and arm64.

```sh
blood check && blood test
blood build redblood.main --opt 3 --lto full -o redblood
./redblood --port 6379 --workers 4 --aof ./redblood.aof
redis-cli -p 6379 SET hello world
```

`./redblood --help` lists every option. Redblood trades some CPU time for latency by default; `--busy-poll 0` turns that off.

## Which commands work

This is a subset of Redis. Anything not listed here answers `ERR unknown command`.

| Group | Commands |
| :-- | :-- |
| Strings | `GET` `SET` (`NX` `XX` `GET` `EX` `PX` `KEEPTTL`) `GETSET` `GETDEL` `SETNX` `SETEX` `PSETEX` `MGET` `MSET` `APPEND` `STRLEN` `GETRANGE` `INCR` `DECR` `INCRBY` `DECRBY` `INCRBYFLOAT` |
| Keys | `DEL` `UNLINK` `EXISTS` `TYPE` `RENAME` `RENAMENX` `KEYS` `SCAN` (`MATCH` `COUNT`) `EXPIRE` `PEXPIRE` `EXPIREAT` `PEXPIREAT` (`NX` `XX` `GT` `LT`) `TTL` `PTTL` `PERSIST` |
| Lists | `LPUSH` `RPUSH` `LPOP` `RPOP` `LLEN` `LINDEX` `LRANGE` `LSET` `LTRIM` |
| Hashes | `HSET` `HMSET` `HSETNX` `HGET` `HMGET` `HGETALL` `HDEL` `HEXISTS` `HLEN` `HKEYS` `HVALS` `HINCRBY` |
| Sets | `SADD` `SREM` `SISMEMBER` `SMEMBERS` `SCARD` `SUNION` `SINTER` `SDIFF` |
| Sorted sets | `ZADD` (`NX` `XX` `GT` `LT` `CH`) `ZREM` `ZSCORE` `ZCARD` `ZCOUNT` `ZINCRBY` `ZRANK` `ZREVRANK` `ZRANGE` and `ZREVRANGE` (by index) `ZRANGEBYSCORE` (`LIMIT`) |
| Transactions | `MULTI` `EXEC` `DISCARD` |
| Pub/Sub | `SUBSCRIBE` `UNSUBSCRIBE` `PUBLISH` `PUBSUB` (`CHANNELS` `NUMSUB`) |
| Server | `PING` `ECHO` `TIME` `AUTH` `HELLO` `CLIENT` (`ID` `SETNAME` `GETNAME`) `INFO` `CONFIG GET` `MEMORY USAGE` `COMMAND` `DBSIZE` `FLUSHDB` `FLUSHALL` `SAVE` `BGREWRITEAOF` `SHUTDOWN` |

**Not there:** `WATCH`, Lua, streams, blocking pops, pattern subscriptions, geo, bitmaps, HyperLogLog, more than one database, ACLs, replication, clustering, TLS.

### Known limits

- `SCAN` cursors are positions, so a scan can miss or repeat keys if others write during it. `KEYS`, `SCAN` and `DBSIZE` visit every shard.
- `--maxmemory` counts keys and values and is split evenly over 64 shards. Expect the process to use about twice a limit of 512 MB, and up to three times a limit of 128 MB, and a shard to evict slightly before the total is reached.
- Evictions are not written to the log. With both `--aof` and an LRU policy, a restart can bring evicted keys back.
- `BGREWRITEAOF` runs in the foreground, and it and `SAVE` pause all clients while they run.
- Snapshots are written on `SAVE` and on clean shutdown, never on a timer.
- `LRANGE`-style commands on very large collections build the whole reply in memory.
- `INCRBYFLOAT` uses 64-bit floats. Valkey on Linux uses 80 or 128 bits, so results can differ from about the 16th digit.
- Hashes, sets, lists and sorted sets are plain containers without Redis's compact encodings.

## How it is tested

- [`tests/test_vs_valkey.py`](tests/test_vs_valkey.py) sends the same random commands to Redblood and Valkey, with wrong types, bad numbers and wrong argument counts, and compares every reply. It covers all 76 data commands with comparable replies.
- [`tests/test_regressions.py`](tests/test_regressions.py) covers whole-server behaviour: crashes in the middle of a log record, a full disk, slow readers, colliding keys, isolation of transactions, memory limits.
- `blood test` runs the unit tests: the hash table against a plain `Map` under random operations, the batched fast path against one command at a time, a RESP parser fuzz test, and log recovery on an in-memory filesystem.

```sh
blood test
python3 tests/test_regressions.py
python3 tests/test_vs_valkey.py        # needs valkey-server or redis-server
```

## What Blood brings

- **Effects are in the signature.** `run_batch` says `needs { std.sys.Fs, std.sys.Clock, std.sys.Stdio }`, so it can't open a socket. Failures are typed too: replaying a log `fails { std.sys.IoError }`, and the caller has to handle it.
- **Swappable services.** Crash recovery is tested with `provide { std.sys.MemFs, std.sys.Clock.Test }`: no temp files, no sleeping, and a TTL expires by moving the clock.
- **Linear types for resources.** Sockets, the log file and connections are `linear`, so leaking one or closing it twice doesn't compile.
- **Allocation budgets as tests.** `@budget(max_heap_allocs: 0)` fails the test if the hot path allocates.
- **Arena storage.** Values that don't fit in a 128-byte bucket go to an append-only arena in 512 KiB chunks, compacted once enough of it is dead.

## Benchmarks

[`bench/run.py`](bench/run.py) runs Redblood, [Microsoft Garnet](https://github.com/microsoft/garnet) 2.2.15 and Valkey 9.2.2 in turns on the same machine. These results are from GitHub's 4-core Linux machines, 2 server threads each, 1,000,000 keys of 64 bytes, no persistence, median of three rounds.

Across 16 workloads on four CPU types, Redblood with default settings was **more than 5% faster than Garnet in 62 of 64 tests and within 5% in the other 2**. Its p99.9 latency was lower in all 64. With one client sending one command at a time it was **1.5 to 2.2 times as fast**, and with batches of 4,096, **1.7 to 3.6 times**.

![Requests per second by batch size on an AMD EPYC 7763](bench/results/epyc-7763.svg)

Requests per second relative to Garnet, and in the last column to Valkey (above 1.00x means Redblood is faster):

| Workload | AMD EPYC 7763 | Intel Xeon 8370C | Arm Neoverse-V3 | Arm Neoverse-N2 | vs Valkey, all four |
| :-- | --: | --: | --: | --: | --: |
| **redis-benchmark** | | | | | |
| GET, 1 client, one at a time | 2.22x | 1.65x | 1.45x | 1.53x | 1.4x to 1.8x |
| GET, 50 clients, one at a time | 1.36x | 1.50x | 1.46x | 1.91x | 1.4x to 1.6x |
| GET, 50 clients, batches of 16 | 1.36x | 1.59x | 1.65x | 2.15x | 1.4x to 1.9x |
| GET, 50 clients, batches of 128 | 1.55x | 1.38x | 2.61x | 1.88x | 3.2x to 3.9x |
| SET, 1 client, one at a time | 2.22x | 1.65x | 1.50x | 1.51x | 1.3x to 2.0x |
| SET, 50 clients, one at a time | 1.36x | 1.50x | 1.46x | 1.91x | 1.4x to 1.5x |
| SET, 50 clients, batches of 16 | 1.32x | 1.47x | 1.62x | 2.29x | 1.8x to 2.7x |
| SET, 50 clients, batches of 128 | 1.52x | 1.53x | 2.59x | 1.91x | 4.2x to 5.3x |
| **client.c** | | | | | |
| GET, 1 client, one at a time | 2.11x | 1.76x | 1.60x | 1.74x | 1.4x to 1.9x |
| GET, 2 clients, batches of 16 | 1.39x | 1.27x | 1.38x | 1.62x | 1.5x to 2.0x |
| GET, 2 clients, batches of 64 | 1.02x | 1.08x | 1.23x | 1.35x | 1.6x to 2.3x |
| GET, 2 clients, batches of 1,024 | 1.80x | 1.86x | 2.56x | 2.28x | 3.6x to 5.8x |
| GET, 2 clients, batches of 4,096 | 1.70x | 2.03x | 2.81x | 2.57x | 4.8x to 6.7x |
| SET, 1 client, one at a time | 2.07x | 1.72x | 1.69x | 1.79x | 1.5x to 2.0x |
| SET, 2 clients, batches of 64 | 1.05x | 1.13x | 1.39x | 1.39x | 2.1x to 3.0x |
| SET, 2 clients, batches of 4,096 | 1.80x | 1.91x | 3.56x | 2.36x | 6.4x to 8.2x |

| Memory with 1,000,000 keys of 64 bytes | Empty | Loaded |
| :-- | --: | --: |
| Redblood | 4 MiB | 149 MiB |
| Garnet | 74 MiB | 309 MiB |
| Valkey | 9 MiB | 122 MiB |

Read these with care:

- **Garnet ran in two setups**, limited to 2 threads and unlimited. Every ratio uses whichever was faster in that test. A larger index and Garnet's full defaults made it no faster overall.
- **Part of the lead is bought with CPU time.** By default a worker checks for more traffic for 50 µs before it sleeps, if workers use at most half the CPUs. With that off (`--busy-poll 0`), Redblood was more than 5% faster in 55 of 64 tests, within 5% in 8 and slower in 1.
- **Client and server share one small virtual machine.** Nothing here shows how either server behaves over a real network or on many cores.
- **Only GET and SET on short strings were measured.** Lists, hashes, sets and sorted sets use plain containers and may well be slower than in Garnet or Valkey.
- **Garnet and Valkey do far more**: clustering, replication, TLS, scripting. Some of Redblood's speed comes from not having them.
- `redis-benchmark` needs more CPU than the servers once commands are batched, which hides differences. [`bench/client.c`](bench/client.c) is lighter and checks every byte of every reply. Its latencies are for a whole batch.

Full results with p50, p99 and p99.9: [EPYC 7763](bench/results/epyc-7763.md), [Xeon 8370C](bench/results/xeon-8370c.md), [Neoverse-V3](bench/results/neoverse-v3.md), [Neoverse-N2](bench/results/neoverse-n2.md). To repeat them, fork the repository and run the Benchmark workflow, or on your own machine:

```sh
GARNET=/path/to/GarnetServer python3 bench/run.py --no-poll
```

### Where the speed comes from

A lookup in a big table mostly waits for memory, about 100 ns each time. A CPU can wait for many of those at once if the code asks for them together.

- **Batches from different clients run as one.** Linux reports about 24 ready connections at a time. Their commands are sorted by shard and run together, so each shard gets dozens of commands instead of one or two, and their waits overlap.
- **Keys and short values share one 128-byte bucket**, so most lookups touch memory once. Longer values live in an arena, and a batch loads all of those before it uses any.
- **Workers poll briefly before sleeping**, because waking a thread takes longer than serving a small request.

## Layout

| File | What it does |
| :-- | :-- |
| [`server.blood`](server.blood) | Event loops, connections, Pub/Sub, transactions, startup and shutdown |
| [`shard.blood`](shard.blood) | The 64 shards, command routing, batched execution, log replay |
| [`store.blood`](store.blood) | Every data command, expiry and eviction |
| [`inline_table.blood`](inline_table.blood) | The string table: 128-byte buckets, linear hashing, overflow arena |
| [`resp.blood`](resp.blood) | RESP parsing and replies |
| [`aof.blood`](aof.blood), [`snapshot.blood`](snapshot.blood) | Persistence |
| [`film/`](film) | The benchmark film: its own package, not part of the server |
| [`research/`](research) | Notes and tools from designing the storage engine. Historical: its numbers don't describe the current code |

`compact_table.blood`, `segmented_table.blood`, `v6_tables.blood` and `sync_bench.blood` are earlier designs. The server uses a few helpers from the first; the rest only serve the `--bench-*` options.

## Licence

[MIT](LICENSE). The fonts in [`film/fonts`](film/fonts) keep their own licence, the SIL Open Font License.
