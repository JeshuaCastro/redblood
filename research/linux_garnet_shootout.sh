#!/usr/bin/env bash
# Reproducible Linux Bare-Metal RealityBench Shootout:
# Redblood v4 vs Microsoft Garnet vs Dragonfly vs Valkey vs Redis
# Usage: ./linux_garnet_shootout.sh [KEYSPACE=10000000] [SERVER_CPUS=0-15] [CLIENT_CPUS=16-31]
set -euo pipefail

KEYSPACE="${1:-10000000}"
SERVER_CPUS="${2:-0-15}"
CLIENT_CPUS="${3:-16-31}"
BENCH_BIN="${BENCH_BIN:-./reality_bench}"

echo "=== Host Hardware & Toolchain Manifest ==="
uname -a
lscpu | grep -E "Model name|CPU\(s\)|Thread|Core|L1d|L2|L3" || true
free -h || true
echo "KEYSPACE=${KEYSPACE} SERVER_CPUS=${SERVER_CPUS} CLIENT_CPUS=${CLIENT_CPUS}"
echo "==========================================="

run_suite() {
    local name="$1"
    local port="$2"
    shift 2
    echo ""
    echo ">>> BENCHMARKING: ${name} (port=${port}, CPUs=${SERVER_CPUS}) <<<"
    taskset -c "$SERVER_CPUS" "$@" > "/tmp/shootout_${name}.log" 2>&1 &
    local pid=$!
    sleep 1.5

    taskset -c "$CLIENT_CPUS" "$BENCH_BIN" --host 127.0.0.1 --port "$port" --preload --keys "$KEYSPACE" --val-bytes 16
    local rss_kb
    rss_kb=$(ps -o rss= -p "$pid" | tr -d ' ')
    echo "  Live RSS: $(awk "BEGIN { printf \"%.1f MiB (%.1f B/key)\", $rss_kb/1024.0, ($rss_kb*1024.0)/$KEYSPACE }")"

    for cfg in \
        "get uniform 64 1" \
        "get uniform 64 4" \
        "get uniform 64 16" \
        "get uniform 16 64" \
        "get uniform 16 256" \
        "get uniform 16 4096" \
        "set uniform 16 4096" \
        "mixed uniform 16 4096" \
        "get zipf 16 64"
    do
        read -r mode dist thr pipe <<< "$cfg"
        taskset -c "$CLIENT_CPUS" "$BENCH_BIN" \
            --host 127.0.0.1 --port "$port" \
            --mode "$mode" --dist "$dist" \
            --threads "$thr" --pipe "$pipe" \
            --keys "$KEYSPACE" --val-bytes 16 --dur 5
    done

    kill -TERM "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    sleep 1
}

command -v redblood       >/dev/null && run_suite "redblood"  17001 redblood --port 17001 --workers 16
command -v valkey-server  >/dev/null && run_suite "valkey"    17002 valkey-server --port 17002 --io-threads 8 --io-threads-do-reads yes --save "" --appendonly no --loglevel warning
command -v redis-server   >/dev/null && run_suite "redis"     17003 redis-server --port 17003 --io-threads 8 --io-threads-do-reads yes --save "" --appendonly no --loglevel warning
command -v dragonfly      >/dev/null && run_suite "dragonfly" 17004 dragonfly --port 17004 --proactor_threads=16 --dbfilename=""
command -v GarnetServer   >/dev/null && run_suite "garnet"    17005 GarnetServer --port 17005 --no-obj --memory 16g
