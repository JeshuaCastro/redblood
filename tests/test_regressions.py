#!/usr/bin/env python3
"""End-to-end regressions: hash flooding, persistence, ordering and backpressure.

    python3 tests/test_regressions.py [name-substring]
"""
import os, random, resource, signal, socket, struct, subprocess, sys, tempfile, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rbtest import BIN, Client, ReplyError, Server, enc

M = (1 << 64) - 1


def test_crafted_colliding_keys():
    """16-byte keys that all collided under the old public, invertible key hash."""
    def key(i):
        w0 = int.from_bytes(b"k%07d" % i, "little")
        a = ((w0 ^ 0x9E3779B97F4A7C15) * 0xBF58476D1CE4E5B9) & M
        return struct.pack("<QQ", w0, a ^ (a >> 31))
    n = 5000
    with Server("--workers", 2) as sv:
        c = sv.client(timeout=0.5)
        c.s.sendall(b"".join(enc("SET", key(i), i) for i in range(n)))
        for i in range(n):
            try:
                assert c.read() == "OK"
            except (socket.timeout, TimeoutError):
                raise AssertionError(f"server stuck after {i} replies, rss={sv.rss_mib():.0f} MiB")
        assert c.pipe([("GET", key(i)) for i in range(n)]) == [b"%d" % i for i in range(n)]
        assert sv.rss_mib() < 200


def test_rdb_plus_aof_does_not_double_apply():
    with tempfile.TemporaryDirectory() as d:
        a = ("--workers", 2, "--rdb", d + "/d.rdbl", "--aof", d + "/a.aof", "--fsync", "always")
        with Server(*a) as sv:
            c = sv.client()
            for _ in range(5):
                c("INCR", "ctr")
            c("RPUSH", "l", "a", "b")
            sv.stop()
        for _ in range(3):
            with Server(*a) as sv:
                c = sv.client()
                assert c("GET", "ctr") == b"5", c("GET", "ctr")
                assert c("LRANGE", "l", 0, -1) == [b"a", b"b"]
                sv.stop()


def test_aof_added_to_existing_rdb_keeps_data():
    with tempfile.TemporaryDirectory() as d:
        rdb, aof = ("--rdb", d + "/d.rdbl"), ("--aof", d + "/a.aof", "--fsync", "always")
        with Server(*rdb) as sv:
            sv.client()("SET", "old", "1")
            sv.stop()
        with Server(*rdb, *aof) as sv:
            c = sv.client()
            assert c("GET", "old") == b"1"
            c("SET", "new", "2")
            sv.stop(signal.SIGKILL)
        with Server(*rdb, *aof) as sv:
            assert sv.client().pipe([("GET", "old"), ("GET", "new")]) == [b"1", b"2"]


def test_relative_ttl_is_not_restarted_by_replay():
    with tempfile.TemporaryDirectory() as d:
        a = ("--workers", 2, "--aof", d + "/a.aof", "--fsync", "always")
        with Server(*a) as sv:
            c = sv.client()
            c("SET", "gone", "x", "PX", 300)
            c("SET", "keep", "x")
            c("EXPIRE", "keep", 100)
            c("SET", "n", 5, "PX", 300)
            time.sleep(0.5)
            c("INCR", "n")
            sv.stop(signal.SIGKILL)
        time.sleep(1.2)
        with Server(*a) as sv:
            c = sv.client()
            assert c("GET", "gone") is None, "expired key came back after restart"
            assert c("PTTL", "keep") <= 98900, c("PTTL", "keep")
            assert c("GET", "n") == b"1" and c("TTL", "n") == -1


def test_writes_after_torn_tail_survive_next_restart():
    with tempfile.TemporaryDirectory() as d:
        p = d + "/a.aof"
        a = ("--workers", 2, "--aof", p, "--fsync", "always")
        with Server(*a) as sv:
            sv.client()("SET", "a", "1")
            sv.stop(signal.SIGKILL)
        with open(p, "ab") as f:
            f.write(b"*3\r\n$3\r\nSET\r\n$1\r\nb\r\n$50\r\nonly-part")
        with Server(*a) as sv:
            sv.client()("SET", "c", "3")
            sv.stop(signal.SIGKILL)
        with Server(*a) as sv:
            assert sv.client().pipe([("GET", k) for k in "abc"]) == [b"1", None, b"3"]


def test_aof_order_matches_execution_order():
    """Hammer the same keys from many connections, then compare live state with replayed state."""
    with tempfile.TemporaryDirectory() as d:
        a = ("--workers", 8, "--aof", d + "/a.aof", "--fsync", "no")
        keys = [f"k{i}" for i in range(4)]
        with Server(*a) as sv:
            def run(t):
                c = sv.client()
                for i in range(400):
                    c.pipe([("SET", k, f"{t}-{i}") for k in keys] + [("APPEND", k, "x") for k in keys])
            for _ in range(5):
                ts = [threading.Thread(target=run, args=(t,)) for t in range(8)]
                [t.start() for t in ts]
                [t.join() for t in ts]
            want = sv.client().pipe([("GET", k) for k in keys])
            sv.stop()
        with Server(*a) as sv:
            got = sv.client().pipe([("GET", k) for k in keys])
            assert got == want, (want, got)


def test_plain_set_after_ttl_set_in_one_pipeline_clears_ttl():
    with Server("--workers", 2) as sv:
        c = sv.client()
        assert c.pipe([("SET", "k", "a", "PX", 150), ("SET", "k", "b")]) == ["OK", "OK"]
        big = [("SET", f"p{i}", "a", "PX", 150) for i in range(64)] + [("SET", f"p{i}", "b") for i in range(64)]
        assert c.pipe(big) == ["OK"] * 128
        time.sleep(0.5)
        assert c("GET", "k") == b"b", "permanent value deleted by the old TTL"
        assert c.pipe([("GET", f"p{i}") for i in range(64)]) == [b"b"] * 64


def test_slow_reader_does_not_grow_memory_without_bound():
    with Server("--workers", 2) as sv:
        c = sv.client()
        c("SET", "big", b"x" * 1_000_000)
        s = socket.create_connection(("127.0.0.1", sv.port))
        s.settimeout(0.3)
        req = enc("GET", "big") * 50
        for _ in range(40):  # asks for 2 GB of replies and never reads them
            try:
                s.sendall(req)
            except (socket.timeout, TimeoutError):
                break
            time.sleep(0.02)
        assert sv.rss_mib() < 600, f"rss={sv.rss_mib():.0f} MiB"
        assert c("PING") == "PONG"
        # the paused client gets everything once it starts reading
        s.settimeout(10)
        want, got = 100 * (1_000_000 + 12), 0
        while got < want:
            b = s.recv(1 << 20)
            assert b
            got += len(b)
        s.close()
        assert c("GET", "big") == b"x" * 1_000_000


def _race(workers, write, read, seconds=1.0, extra=()):
    """Runs `write(client)` on 4 connections while 4 more check that `read(client)` is consistent."""
    with Server("--workers", workers, *extra) as sv:
        end, bad, reads = time.time() + seconds, [], [0]

        def loop(fn, check):
            c = sv.client()
            while time.time() < end and not bad:
                r = fn(c)
                if check:
                    reads[0] += 1
                    if r[0] != r[1]:
                        bad.append(r)
        ts = [threading.Thread(target=loop, args=(write, False)) for _ in range(4)]
        ts += [threading.Thread(target=loop, args=(read, True)) for _ in range(4)]
        [t.start() for t in ts]
        [t.join() for t in ts]
        assert not bad, f"saw a half-applied write: {bad[0]}"
        assert reads[0] > 100, reads


def test_transactions_are_isolated():
    keys = [f"k{i}" for i in range(40)]
    _race(8, lambda c: c.pipe([("MULTI",)] + [("INCR", k) for k in keys] + [("EXEC",)]),
          lambda c: (lambda r: (r[0], r[-1]))(c.pipe([("MULTI",)] + [("GET", k) for k in keys] + [("EXEC",)])[-1]))


def test_mset_and_mget_are_atomic():
    keys = [f"k{i}" for i in range(200)]
    n = iter(range(10**9))
    def write(c):
        v = next(n)
        c("MSET", *[x for k in keys for x in (k, v)])
    def read(c):
        s = set(c("MGET", *keys))
        return (len(s), 1)
    _race(8, write, read)


def test_exec_refuses_a_transaction_with_a_bad_command():
    with Server("--workers", 2) as sv:
        c = sv.client()
        for bad in (("NOSUCH", "x"), ("GET",), ("BAD\r\n+OK", "x"), ("SAVE",)):
            r = c.pipe([("MULTI",), ("SET", "k", "1"), bad, ("SET", "k2", "1"), ("EXEC",), ("GET", "k")])
            assert r[0] == "OK" and r[1] == "QUEUED" and isinstance(r[2], ReplyError), (bad, r)
            assert isinstance(r[4], ReplyError) and str(r[4]).startswith("EXECABORT"), (bad, r)
            assert r[5] is None, (bad, r)
        r = c.pipe([("MULTI",), ("SET", "k", "a"), ("INCR", "k"), ("GET", "k"), ("EXEC",)])[-1]
        assert r[0] == "OK" and isinstance(r[1], ReplyError) and r[2] == b"a", r


def test_deadlines_use_unix_time():
    """The clock used to count from boot, so saved deadlines were wrong after a restart of the machine."""
    with tempfile.TemporaryDirectory() as d:
        with Server("--workers", 2, "--aof", d + "/a.aof", "--fsync", "always") as sv:
            c = sv.client()
            c("SET", "k", "v")
            c("EXPIREAT", "k", int(time.time()) + 1000)
            assert 998 <= c("TTL", "k") <= 1000, c("TTL", "k")
            c("PEXPIREAT", "k", int(time.time() * 1000) - 5)
            assert c("GET", "k") is None
        logged = int(open(d + "/a.aof", "rb").read().split(b"#TS:")[1].split(b"\r")[0])
        assert abs(logged / 1000 - time.time()) < 60, logged


def test_expire_gt_and_lt():
    with Server("--workers", 2) as sv:
        c = sv.client()
        c("SET", "k", "v")
        assert c("EXPIRE", "k", 100, "GT") == 0 and c("TTL", "k") == -1     # no TTL counts as forever
        assert c("EXPIRE", "k", 100, "LT") == 1 and c("TTL", "k") == 100
        assert c("EXPIRE", "k", 50, "GT") == 0 and c("EXPIRE", "k", 200, "LT") == 0 and c("TTL", "k") == 100
        assert c("EXPIRE", "k", 200, "GT") == 1 and c("TTL", "k") == 200
        assert c("EXPIRE", "k", 50, "LT") == 1 and c("TTL", "k") == 50


def test_half_a_logged_transaction_is_not_replayed():
    with tempfile.TemporaryDirectory() as d:
        a = ("--workers", 2, "--aof", d + "/a.aof", "--fsync", "always")
        with Server(*a) as sv:
            c = sv.client()
            c("SET", "a", "0")
            c.pipe([("MULTI",), ("SET", "a", "1"), ("SET", "b", "1"), ("EXEC",)])
            sv.stop(signal.SIGKILL)
        raw = open(d + "/a.aof", "rb").read()
        for cut in range(raw.index(b"MULTI"), len(raw)):
            open(d + "/a.aof", "wb").write(raw[:cut])
            with Server(*a) as sv:
                assert sv.client().pipe([("GET", "a"), ("GET", "b")]) == [b"0", None], cut
        open(d + "/a.aof", "wb").write(raw)
        with Server(*a) as sv:
            assert sv.client().pipe([("GET", "a"), ("GET", "b")]) == [b"1", b"1"]


def test_no_write_is_acknowledged_when_the_log_is_full():
    def small_files():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (100_000, 100_000))
    with tempfile.TemporaryDirectory() as d:
        a = ("--workers", 2, "--aof", d + "/a.aof", "--fsync", "always")
        acked = 0
        with Server(*a, preexec_fn=small_files) as sv:
            c = sv.client()
            try:
                for i in range(2000):
                    if c("SET", f"k{i}", "x" * 200) != "OK":
                        break
                    acked = i + 1
            except (EOFError, OSError, ReplyError):
                pass
        assert 100 < acked < 1000, acked
        with Server(*a) as sv:
            lost = [i for i, v in enumerate(sv.client().pipe([("GET", f"k{i}") for i in range(acked)])) if v is None]
            assert not lost, f"{len(lost)} of {acked} acknowledged writes are gone"


def test_maxmemory_bounds_real_memory():
    with Server("--workers", 4, "--maxmemory", "128mb", "--maxmemory-policy", "allkeys-lru") as sv:
        c = sv.client()
        for b in range(0, 400_000, 2000):
            assert all(r == "OK" for r in c.pipe([("SET", f"k{i}", "v" * (i * 37 % 2000)) for i in range(b, b + 2000)]))
        used = int(c("INFO").split(b"used_memory:")[1].split(b"\r")[0])
        assert used <= 128 << 20, used
        assert c("DBSIZE") > 20_000
        # Dead space, tables and freed pages come on top, 220 to 350 MiB in all on macOS. This only
        # catches a limit that does nothing: the test writes about 400 MiB of values.
        assert sv.rss_mib() < 400, f"limit 128 MiB, resident {sv.rss_mib():.0f} MiB"


def test_a_limit_too_small_to_split_is_refused():
    p = subprocess.run([BIN, "--port", "1", "--maxmemory", "2kb"], capture_output=True, text=True, timeout=5)
    assert p.returncode == 2 and "at least 1mb" in p.stderr, p


def test_batches_from_many_clients_at_once():
    """Batches that are ready together run as one, and each client must get its own replies back."""
    r = random.Random(7)
    with Server("--workers", 1) as sv:
        cs = [sv.client() for _ in range(24)]
        model = [{} for _ in cs]
        for c in cs:
            assert c("PING") == "PONG"                                   # the worker has all of them
        for _ in range(150):
            jobs = []
            for i, m in enumerate(model):
                kind, wire, want = r.choice(["get", "set", "mixed", "other"]), [], []
                for _ in range(r.choice([0, 3, 8, 16, 60, 128])):
                    k = f"c{i}:{r.randrange(40)}" + "k" * r.choice([0, 0, 30, 100])
                    op = {"mixed": r.choice(["get", "set"]), "other": r.choice(["get", "set", "append", "del"])}.get(kind, kind)
                    v = chr(97 + r.randrange(26)) * r.choice([0, 1, 9, 20, 64, 99, 100, 700])
                    if op == "get":
                        wire.append(enc("GET", k)); want.append(m[k].encode() if k in m else None)
                    elif op == "set":
                        wire.append(enc("SET", k, v)); want.append("OK"); m[k] = v
                    elif op == "append":
                        wire.append(enc("APPEND", k, v)); m[k] = m.get(k, "") + v; want.append(len(m[k]))
                    else:
                        wire.append(enc("DEL", k)); want.append(int(m.pop(k, None) is not None))
                b = b"".join(wire)
                jobs.append((b, r.choice([len(b), len(b), r.randrange(len(b) + 1)]), want))
            sv.p.send_signal(signal.SIGSTOP)
            for c, (b, cut, _) in zip(cs, jobs):
                c.s.sendall(b[:cut])
            sv.p.send_signal(signal.SIGCONT)
            for c, (b, cut, _) in zip(cs, jobs):
                c.s.sendall(b[cut:])
            for i, (c, (_, _, want)) in enumerate(zip(cs, jobs)):
                for n, w in enumerate(want):
                    got = c.read()
                    assert got == w, (i, n, len(want), str(got)[:60], str(w)[:60])
        assert cs[0]("DBSIZE") == sum(map(len, model))


def test_busy_polling_stops_when_traffic_does():
    with Server("--workers", 2, "--busy-poll", 1000) as sv:
        c = sv.client()
        for i in range(2000):
            assert c("SET", "k", i) == "OK" and c("GET", "k") == str(i).encode()
        cpu = lambda: sum(float(x) * m for x, m in zip(reversed(subprocess.run(
            ["ps", "-o", "time=", "-p", str(sv.p.pid)], capture_output=True, text=True).stdout.strip().split(":")), (1, 60, 3600)))
        time.sleep(0.2)
        before = cpu()
        time.sleep(3)
        assert cpu() - before <= 1, "an idle server kept spinning"      # Linux ps counts whole seconds
        assert c("GET", "k") == b"1999"


def _run(name):
    t = time.time()
    try:
        globals()[name]()
        return name, None, time.time() - t
    except Exception as e:
        return name, f"{type(e).__name__}: {str(e)[:300]}", time.time() - t


if __name__ == "__main__":
    # Each test starts its own server on its own port, so a few can run at once.
    from concurrent.futures import ProcessPoolExecutor
    pat = sys.argv[1] if len(sys.argv) > 1 else ""
    names = [n for n in list(globals()) if n.startswith("test_") and pat in n]
    bad = 0
    with ProcessPoolExecutor(max_workers=3) as ex:
        for name, err, dt in ex.map(_run, names):
            bad += err is not None
            print(f"{'FAIL' if err else 'PASS'} {name} ({dt:.1f}s){': ' + err if err else ''}", flush=True)
    sys.exit(1 if bad else 0)
