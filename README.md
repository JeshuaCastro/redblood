# Redblood

A Redis-compatible in-memory server written from scratch in [Blood](https://github.com/anomalyco/blood). It speaks RESP2, runs one event loop per core over 64 lock-striped shards, and can persist to an append-only log or a snapshot. There is no garbage collector, no `std.Unsafe`, and no dependency outside Blood's standard library.

> [!WARNING]
> **Pre-alpha. Use it only for experiments on a machine or network you trust.**
> Blood itself is young, and this server is younger. It has no TLS, and Blood's own TLS and crypto have not been audited. `--requirepass` compares a plaintext password sent over a plaintext connection. The on-disk formats may change without notice. Don't keep your only copy of anything in it.

## Build and run

Redblood is pinned to **Blood 0.0.22** (`toolchain` in [`package.blood`](package.blood)). Developed and tested on macOS on Apple silicon; Linux is untested.

```sh
blood check && blood test
blood build redblood.main --opt 3 --lto full -o redblood
./redblood --port 6379 --workers 4 --aof ./redblood.aof
redis-cli -p 6379 SET hello world
```

`./redblood --help` lists every option.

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
- `--maxmemory` counts keys and values and is split evenly over 64 shards. Expect the process to use up to about twice the limit, and a shard to evict slightly before the total is reached.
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

[`bench/run.py`](bench/run.py) runs Redblood, [Microsoft Garnet](https://github.com/microsoft/garnet) and Valkey (or Redis) one after another on the same machine with `redis-benchmark`, and reports requests per second, p50, p99 and p99.9 latency, and memory. It takes about six minutes. [`bench/chart.py`](bench/chart.py) draws the result.

```sh
GARNET=/path/to/GarnetServer python3 bench/run.py && python3 bench/chart.py
```

**There are no published speed results yet.** The only full run so far was on a laptop on battery with other work running, and its rounds varied by up to 41%, so it isn't worth quoting. The script now refuses to run on battery and repeats measurements that other programs disturbed. Results will go here after a clean run.

Memory doesn't depend on that. Resident memory with 1,000,000 string keys of 64 bytes (Redblood 0.1.0, Garnet `178f0aa`, Valkey 9.2.2, median of three starts):

| Server | Empty | Loaded |
| :-- | --: | --: |
| Redblood | 5 MiB | 159 MiB |
| Garnet (`--memory 4g --index 512m`) | 87 MiB | 703 MiB |
| Valkey | 8 MiB | 137 MiB |

Garnet reserves its index up front, so much of its figure is that setting rather than cost per key.

## Layout

| File | What it does |
| :-- | :-- |
| [`server.blood`](server.blood) | Event loops, connections, Pub/Sub, transactions, startup and shutdown |
| [`shard.blood`](shard.blood) | The 64 shards, command routing, batched execution, log replay |
| [`store.blood`](store.blood) | Every data command, expiry and eviction |
| [`inline_table.blood`](inline_table.blood) | The string table: 128-byte buckets, linear hashing, overflow arena |
| [`resp.blood`](resp.blood) | RESP parsing and replies |
| [`aof.blood`](aof.blood), [`snapshot.blood`](snapshot.blood) | Persistence |
| [`research/`](research) | Notes and tools from designing the storage engine. Historical: its numbers don't describe the current code |

`compact_table.blood`, `segmented_table.blood`, `v6_tables.blood` and `sync_bench.blood` are earlier designs. The server uses a few helpers from the first; the rest only serve the `--bench-*` options.

## Licence

No licence has been chosen yet, so for now you can read the code but have no general permission to reuse it.
