#!/usr/bin/env python3
"""Sends the same random commands to Redblood and to Valkey (or Redis) and compares every reply.

    python3 tests/test_vs_valkey.py [commands-per-seed] [seed ...]

Covers every data command Redblood claims, with wrong types, bad numbers and wrong argument counts.
Unordered replies are compared as sets. Errors only have to be errors on both sides: when a call is
wrong in two ways, the servers may complain about different ones.
"""
import random, re, shutil, subprocess, sys, tempfile, time, os
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rbtest import ROOT, Client, ReplyError, Server, free_port

UNORDERED = {"SMEMBERS", "SUNION", "SINTER", "SDIFF", "HKEYS", "HVALS", "KEYS"}
# TIME, INFO, SCAN, CONFIG, MEMORY, COMMAND and the connection commands legitimately differ.
SKIP = {"TIME", "INFO", "SCAN", "CONFIG", "MEMORY", "COMMAND"}


def table():
    """Command names and arities from commands.blood, so a new command can't be left untested."""
    out = {}
    for names, n in re.findall(r'^\s+((?:"[A-Z]+"(?: \| )?)+) => (-?\d+)i64', open(os.path.join(ROOT, "commands.blood")).read(), re.M):
        for name in re.findall(r'"([A-Z]+)"', names):
            out[name] = int(n)
    return out


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)
        self.t = {k: v for k, v in table().items() if k not in SKIP}
        self.names = sorted(self.t)

    def key(self):
        return self.r.choice(["a", "b", "c", "n1", "n2", "l1", "l2", "h1", "h2", "s1", "s2", "z1", "z2", "a-key-longer-than-sixteen-bytes", ""])

    def val(self):
        r = self.r
        return r.choice(["", "x", "hello", "0", "-1", "7", "42", "007", "+5", " 5", "1e3", "3.5", "-0.25", "9223372036854775807",
                         "-9223372036854775808", "9223372036854775808", "sixteen-bytes-ok", "Y" * r.choice([23, 24, 25, 29, 30, 127, 128, 300]), b"\x00\r\n\xff"])

    def num(self):
        return str(self.r.choice([0, 1, 2, 3, -1, -2, -100, 5, 100, "x", "1.5", "9223372036854775807"]))

    def score(self):
        return str(self.r.choice([0, 1, 2, -3, 2.5, "inf", "-inf", "nan", "abc", "(1", 1e20]))

    def member(self):
        return self.r.choice(["m1", "m2", "m3", "m4", "", "a-member-longer-than-sixteen-b"])

    def cmd(self):
        r, k = self.r, self.key
        n = r.choice(self.names)
        if r.random() < 0.02:                       # wrong argument count
            # A random TTL could run out mid-test, and Valkey counts expired keys until it sweeps them.
            most = 1 if n in ("SETEX", "PSETEX", "EXPIRE", "PEXPIRE", "INCRBYFLOAT") else 4
            return (n, *[self.val() for _ in range(r.randrange(most))])
        if r.random() < 0.3:                        # keep the common types populated
            n = r.choice(["SET", "RPUSH", "HSET", "SADD", "ZADD", "INCR"])
        if n in ("SET",):
            o = r.choice([(), (), (), ("NX",), ("XX",), ("EX", "100"), ("PX", "100000"), ("KEEPTTL",), ("EX", "0"), ("EX", "x"), ("NX", "XX"), ("BOGUS",), ("EX",), ("NX", "EX", "50"), ("GET",)])
            if o == ("GET",):
                o = ()
            return (n, k(), self.val(), *o)
        if n in ("GETSET", "SETNX", "APPEND"): return (n, k(), self.val())
        if n == "INCRBYFLOAT":                      # small steps: Valkey computes in more than 64 bits
            return ("SET" if r.random() < 0.5 else n, k(), r.choice(["1", "-2.5", "0.125", "3e2", "+5", "inf", "nan", "x", " 1", ""]))
        if n in ("INCRBY", "DECRBY"): return (n, k(), r.choice([self.num(), self.val()]))
        if n in ("SETEX", "PSETEX"): return (n, k(), r.choice(["100000", "0", "-1", "x"]), self.val())
        if n == "GETRANGE": return (n, k(), self.num(), self.num())
        if n in ("DEL", "UNLINK", "EXISTS", "MGET", "SUNION", "SINTER", "SDIFF"): return (n, *[k() for _ in range(r.randint(1, 3))])
        if n == "MSET": return (n, *[x for _ in range(r.randint(1, 3)) for x in (k(), self.val())])
        if n in ("EXPIRE", "PEXPIRE"): return (n, k(), r.choice(["100000", "0", "-1", "x"]), *r.choice([(), (), ("NX",), ("XX",), ("GT",), ("LT",)]))
        if n in ("EXPIREAT", "PEXPIREAT"):
            now = int(time.time())
            t = r.choice([99999999999, now + 5000, now - 5000, 0, 1, "x"])
            return (n, k(), str(t * 1000 if n[0] == "P" and t != "x" else t), *r.choice([(), (), ("NX",), ("GT",)]))
        if n in ("RENAME", "RENAMENX"): return (n, k(), k())
        if n == "KEYS": return (n, r.choice(["*", "a*", "?1", "[hl]1", "[^a]*", "nope"]))
        if n in ("FLUSHDB", "FLUSHALL"): return (n,) if r.random() < 0.05 else ("DBSIZE",)
        if n in ("DBSIZE", "PING"): return (n,)
        if n == "ECHO": return (n, self.val())
        if n in ("LPUSH", "RPUSH"): return (n, r.choice(["l1", "l2", k()]), *[self.val() for _ in range(r.randint(1, 3))])
        if n in ("LPOP", "RPOP"): return (n, k(), *r.choice([(), (), (self.num(),)]))
        if n == "LINDEX": return (n, k(), self.num())
        if n in ("LRANGE", "LTRIM"): return (n, k(), self.num(), self.num())
        if n == "LSET": return (n, k(), self.num(), self.val())
        if n in ("HSET", "HMSET"): return (n, r.choice(["h1", "h2", k()]), *[x for _ in range(r.randint(1, 3)) for x in (self.member(), self.val())], *r.choice([(), (), (), ("odd",)]))
        if n == "HSETNX": return (n, k(), self.member(), self.val())
        if n == "HINCRBY": return (n, k(), self.member(), self.num())
        if n in ("HGET", "HEXISTS", "SISMEMBER", "ZSCORE", "ZRANK", "ZREVRANK"): return (n, k(), self.member())
        if n in ("HMGET", "HDEL", "SADD", "SREM", "ZREM"): return (n, k(), *[self.member() for _ in range(r.randint(1, 3))])
        if n == "ZADD": return (n, r.choice(["z1", "z2", k()]), *[x for _ in range(r.randint(1, 3)) for x in (self.score(), self.member())])
        if n == "ZINCRBY": return (n, k(), self.score(), self.member())
        if n == "ZCOUNT": return (n, k(), self.score(), self.score())
        if n in ("ZRANGE", "ZREVRANGE"): return (n, k(), self.num(), self.num(), *r.choice([(), ("WITHSCORES",)]))
        if n == "ZRANGEBYSCORE": return (n, k(), self.score(), self.score(), *r.choice([(), ("WITHSCORES",), ("LIMIT", "0", "1"), ("LIMIT", "1", "-1")]))
        return (n, k())


def norm(cmd, v):
    if isinstance(v, ReplyError):
        return "error"
    if isinstance(v, list):
        if cmd[0] == "HGETALL":
            return sorted(zip(v[::2], v[1::2]))
        return sorted(v) if cmd[0] in UNORDERED else [norm(cmd, x) for x in v]
    if isinstance(v, bytes) and re.fullmatch(rb"-?(\d+\.\d+|\d{20,})" if cmd[0] != "INCRBYFLOAT" else rb"-?\d+(\.\d+)?", v):
        return float(f"{float(v):.14g}")            # Valkey computes INCRBYFLOAT in 80 or 128 bits on Linux
    if cmd[0] in ("EXPIRE", "PEXPIRE") and {"GT", "LT"} & set(cmd[3:]) and v in (0, 1):
        return "0 or 1"                             # depends on the millisecond; see test_expire_gt_and_lt
    if cmd[0] in ("PTTL", "TTL") and isinstance(v, int) and v > 0:
        return "ttl", round(v, -3 if cmd[0] == "PTTL" else -1) // (10000 if cmd[0] == "PTTL" else 10)
    return v


def run(seed, total):
    ref_bin = shutil.which("valkey-server") or shutil.which("redis-server")
    port = free_port()
    found = {}
    with tempfile.TemporaryDirectory() as d:
        ref = subprocess.Popen([ref_bin, "--port", str(port), "--save", "", "--appendonly", "no", "--dir", d], stdout=subprocess.DEVNULL)
        try:
            for _ in range(100):
                try:
                    a = Client(port)
                    break
                except OSError:
                    time.sleep(0.05)
            with Server("--workers", 1 + seed % 8) as sv:
                b, g = sv.client(), Gen(seed)
                for _ in range(0, total, 100):
                    cmds = [g.cmd() for _ in range(100)]
                    # C reads a score bound of "\0..." as an empty string, so as 0. Redblood refuses it.
                    cmds = [c for c in cmds if not (c[0] in ("ZCOUNT", "ZRANGEBYSCORE") and b"\x00\r\n\xff" in c[2:4])]
                    log = []
                    for c, x, y in zip(cmds, a.pipe(cmds), b.pipe(cmds)):
                        log.append(c)
                        if norm(c, x) == norm(c, y) and c[0] == "INCRBYFLOAT" and x != y:
                            # Same number, but Valkey stored more digits, so later lengths would differ.
                            a("FLUSHALL"), b("FLUSHALL")
                            break
                        if norm(c, x) != norm(c, y):
                            # Everything after the first difference may follow from it: start again.
                            found.setdefault(c[0], []).append((c, x, y, [p for p in log[-40:-1] if set(p[1:]) & set(c[1:2])][-3:]))
                            a("FLUSHALL"), b("FLUSHALL")
                            break
        finally:
            ref.kill()
            ref.wait()
    return found


if __name__ == "__main__":
    total = int(sys.argv[1]) if len(sys.argv) > 1 else 100_000
    seeds = [int(x) for x in sys.argv[2:]] or [1, 2, 3, 4]
    found = {}
    with ProcessPoolExecutor(max_workers=4) as ex:
        for f in ex.map(run, seeds, [total] * len(seeds)):
            for k, v in f.items():
                found.setdefault(k, []).extend(v)
    for name, diffs in sorted(found.items()):
        print(f"DIFF {name}: {len(diffs)} times")
        for c, x, y, before in diffs[:3]:
            print(f"   {c}  after {before}\n     valkey   {x!r:.150}\n     redblood {y!r:.150}")
    print(f"{'FAIL' if found else 'PASS'}: {total * len(seeds):,} commands, {len(table()) - len(SKIP)} command names, {len(found)} with differences")
    sys.exit(1 if found else 0)
