#!/usr/bin/env python3
"""Redblood vs Microsoft Garnet vs Valkey/Redis on this machine.

    python3 bench/run.py                        # every server it can find, about ten minutes
    python3 bench/run.py --rounds 5 --threads 8

Two load generators: redis-benchmark, which everyone knows but which needs more CPU than these servers do
once commands are batched, and bench/client.c, which is light enough for large batches and checks every
byte of every reply.

Needs a C compiler, a built ./redblood, plus valkey-server or redis-server (which bring redis-benchmark).
For Garnet, set GARNET to the GarnetServer binary (and DOTNET_ROOT if .NET is not in its default place).

One server runs at a time, with persistence off and the same number of threads. Garnet also runs with as
many threads as it likes, and "vs Garnet" compares with whichever of the two was faster in that workload. The order rotates
each round and the table reports medians. redis-benchmark notices the end of a multi-threaded run on a
250 ms timer, so each run is sized to last --seconds; at 4 s that rounding is at most about 6%. If
other programs used more than --max-other CPU cores during a run, it is repeated (up to 4 times); the
speed itself never decides that. Client and server share the CPU, so these are results for one machine,
not a ceiling. Writes bench/results/latest.json and latest.md.
"""
import argparse, ctypes, json, os, platform, re, resource, shutil, socket, statistics, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CASES = [(1, 1, 20_000), (50, 1, 80_000), (50, 16, 1_000_000), (50, 128, 2_000_000)]  # clients, pipeline, first guess at requests/s
OWN = [("get", 1), ("get", 16), ("get", 64), ("get", 1024), ("get", 4096), ("set", 1), ("set", 64), ("set", 4096)]  # bench/client.c, pipeline


def sh(*a):
    try:
        return subprocess.run(a, capture_output=True, text=True, timeout=20).stdout.strip()
    except (OSError, subprocess.TimeoutExpired):
        return ""


def machine_cpu():
    """CPU seconds used so far by the whole machine."""
    if sys.platform == "darwin":
        t, n = (ctypes.c_uint * 4)(), ctypes.c_uint(4)             # user, system, idle, nice
        lib = ctypes.CDLL(None)
        lib.mach_host_self.restype = ctypes.c_uint
        lib.host_statistics(lib.mach_host_self(), 3, t, ctypes.byref(n))
        return (t[0] + t[1] + t[3]) / 100
    v = [int(x) for x in open("/proc/stat").readline().split()[1:]]
    return (sum(v[:3]) + sum(v[5:8])) / os.sysconf("SC_CLK_TCK")


def our_cpu(pid):
    """CPU seconds used so far by one server and by everything this script ran to completion."""
    t = 0.0
    for part in sh("ps", "-o", "time=", "-p", str(pid)).replace("-", ":").split(":"):
        t = t * 60 + float(part or 0)
    r = resource.getrusage(resource.RUSAGE_CHILDREN)
    return t + r.ru_utime + r.ru_stime


def own_client(exe, port, op, clients, pipeline, a):
    out = subprocess.run([exe, "--port", str(port), "--mode", op, "--threads", str(clients), "--pipe", str(pipeline), "--keys", str(a.keys),
                          "--val-bytes", str(a.size), "--dur", str(a.seconds / 2)], capture_output=True, text=True, timeout=120).stdout
    us = lambda q: int(re.search(q + r"= *(\d+)", out).group(1)) / 1000
    assert "err=0" in out, out
    return {"rps": float(re.search(r"(\d+) ops/s", out).group(1)), "p50": us("p50"), "p99": us("p99"), "p99.9": us(r"p99\.9")}


def quiet(sv, a, measure):
    best = None
    for _ in range(4):
        t0, m0, o0 = time.time(), machine_cpu(), our_cpu(sv.p.pid)
        res = measure()
        other = (machine_cpu() - m0 - (our_cpu(sv.p.pid) - o0)) / (time.time() - t0)
        res["other_cores"] = round(max(0.0, other), 2)
        if best is None or res["other_cores"] < best["other_cores"]:
            best = res
        if best["other_cores"] <= a.max_other:
            break
        print(f"      other programs used {other:.1f} cores, repeating", flush=True)
        time.sleep(2)
    return best


def power_problem():
    """A Mac on battery, or charging from nearly empty, slows its CPU without reporting it."""
    b = sh("pmset", "-g", "batt") if sys.platform == "darwin" else ""
    pct = re.search(r"(\d+)%", b)
    if "Battery Power" in b:
        return "running on battery"
    return f"battery at {pct[1]}%" if pct and int(pct[1]) < 20 else ""


def servers(a):
    out = {}
    rb = os.path.join(ROOT, "redblood")
    if os.path.exists(rb):
        out["Redblood"] = [rb, "--workers", str(a.threads)]
        if a.busy_poll:
            out["Redblood, busy poll"] = out["Redblood"] + ["--busy-poll", str(a.busy_poll)]
    g = os.environ.get("GARNET") or shutil.which("GarnetServer")
    if g:
        # Neither is always faster: the limit helps Garnet with few clients and hurts it with many.
        free = [g, "--bind", "127.0.0.1", "--no-obj", "--memory", "4g", "--index", "128m"]
        out["Garnet"] = free + ["--minthreads", str(a.threads), "--maxthreads", str(a.threads)]
        out["Garnet, free threads"] = free
        if a.tune_garnet:                           # only Garnet, set up in different ways
            return {"Garnet": out["Garnet"], "Garnet, free threads": free, "Garnet, 512m index": ["512m" if x == "128m" else x for x in out["Garnet"]],
                    "Garnet, all defaults": [g, "--bind", "127.0.0.1"]}
    v = shutil.which("valkey-server") or shutil.which("redis-server")
    if v:
        out["Valkey" if "alkey" in sh(v, "--version") else "Redis"] = [
            v, "--save", "", "--appendonly", "no", "--io-threads", str(a.threads)]
    return out


class Running:
    """Starts a server, loads the keys, and watches resident memory until it stops."""
    def __init__(self, cmd, port, keys, size):
        self.port, self.peak = port, 0
        self.p = subprocess.Popen(cmd + ["--port", str(port)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd="/tmp")
        for _ in range(200):
            try:
                s = socket.create_connection(("127.0.0.1", port), timeout=30)
                break
            except OSError:
                if self.p.poll() is not None:
                    raise RuntimeError(f"{cmd[0]} exited with {self.p.returncode}")
                time.sleep(0.05)
        self.rss_empty = self.rss()
        val = b"$%d\r\n%s\r\n" % (size, b"x" * size)
        step = 5000
        for b in range(0, keys, step):
            n = min(step, keys - b)
            s.sendall(b"".join(b"*3\r\n$3\r\nSET\r\n$16\r\nkey:%012d\r\n" % i + val for i in range(b, b + n)))
            got = 0
            while got < 5 * n:
                got += len(s.recv(1 << 16))
        s.sendall(b"*1\r\n$6\r\nDBSIZE\r\n")
        assert s.recv(64) == b":%d\r\n" % keys, "wrong key count after loading"
        s.close()
        self.rss_loaded = self.rss()
        self.live = True
        self.t = threading.Thread(target=self._watch, daemon=True)
        self.t.start()

    def rss(self):
        v = int(sh("ps", "-o", "rss=", "-p", str(self.p.pid)) or 0) / 1024
        self.peak = max(self.peak, v)
        return v

    def _watch(self):
        while self.live:
            self.rss()
            time.sleep(0.2)

    def stop(self):
        self.live = False
        self.t.join()
        self.p.terminate()
        try:
            self.p.wait(10)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()


def bench(tool, port, op, clients, pipeline, n, a):
    out = subprocess.run([tool, "-h", "127.0.0.1", "-p", str(port), "-t", op, "-c", str(clients), "-P", str(pipeline), "-n", str(n),
                          "-r", str(a.keys), "-d", str(a.size), "--threads", str(min(a.client_threads, clients)), "--precision", "3"],
                         capture_output=True, text=True, timeout=120).stdout.replace("\r", "\n")
    rps = float(re.search(r"throughput summary: ([\d.]+)", out).group(1))
    dist = [(float(p), float(ms)) for p, ms in re.findall(r"([\d.]+)% <= ([\d.]+) milliseconds", out.split("Cumulative distribution")[0])]
    at = lambda q: next(ms for p, ms in dist if p >= q)
    return {"rps": rps, "p50": at(50), "p99": at(99), "p99.9": at(99.9)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ncpu = os.cpu_count() or 4
    ap.add_argument("--rounds", type=int, default=3)
    ap.add_argument("--seconds", type=float, default=4.0, help="rough length of each measurement")
    ap.add_argument("--keys", type=int, default=1_000_000)
    ap.add_argument("--size", type=int, default=64, help="value size in bytes")
    ap.add_argument("--threads", type=int, default=max(1, ncpu // 2), help="server threads")
    ap.add_argument("--client-threads", type=int, default=max(1, ncpu // 2))
    ap.add_argument("--busy-poll", type=int, default=0, help="also run Redblood with this --busy-poll")
    ap.add_argument("--tune-garnet", action="store_true", help="compare ways to set up Garnet, to pick its best")
    ap.add_argument("--max-other", type=float, default=1.0, help="CPU cores other programs may use before a run is repeated")
    ap.add_argument("--out", default=os.path.join(ROOT, "bench", "results"))
    ap.add_argument("--anyway", action="store_true", help="run even on battery power")
    a = ap.parse_args()
    power = power_problem()
    if power and not a.anyway:
        sys.exit(f"{power}: the CPU may be throttled. Plug in a full-size charger, or pass --anyway.")
    tool = shutil.which("valkey-benchmark") or shutil.which("redis-benchmark")
    svs = servers(a)
    if not tool or len(svs) < 2:
        sys.exit(f"need redis-benchmark and at least two servers; found {list(svs)}, benchmark tool {tool}")
    exe = os.path.join(tempfile.mkdtemp(), "client")
    subprocess.run([os.environ.get("CC", "cc"), "-O3", "-pthread", "-o", exe, os.path.join(ROOT, "bench", "client.c"), "-lm"], check=True)
    runs, mem, speed = {}, {}, {}
    names = list(svs)
    for r in range(a.rounds):
        for name in names[r % len(names):] + names[:r % len(names)]:
            sv = Running(svs[name], 17000 + os.getpid() % 1000, a.keys, a.size)
            try:
                def record(key, res):
                    runs.setdefault(key, []).append(res)
                    print(f"round {r + 1} {name:32} {key[0]:15} {key[1].upper()} c={key[2]:<3} P={key[3]:<4} {res['rps']:>12,.0f}/s  p99 {res['p99']:.3f} ms  others {res['other_cores']} cores", flush=True)
                for op in ("get", "set"):
                    for clients, pipeline, guess in CASES:
                        key = ("redis-benchmark", op, clients, pipeline, name)
                        if key not in speed:
                            speed[key] = bench(tool, sv.port, op, clients, pipeline, int(guess * min(1.0, a.seconds)), a)["rps"]
                        res = quiet(sv, a, lambda: bench(tool, sv.port, op, clients, pipeline, int(speed[key] * a.seconds), a))
                        speed[key] = res["rps"]
                        record(key, res)
                sh(exe, "--port", str(sv.port), "--preload", "--keys", str(a.keys), "--val-bytes", str(a.size))
                for op, pipeline in OWN:
                    clients = 1 if pipeline == 1 else a.client_threads
                    record(("client.c", op, clients, pipeline, name), quiet(sv, a, lambda: own_client(exe, sv.port, op, clients, pipeline, a)))
            finally:
                sv.stop()
            mem.setdefault(name, []).append((sv.rss_empty, sv.rss_loaded, sv.peak))
    med = lambda xs: statistics.median(xs)
    rows = [{"tool": t, "op": op.upper(), "clients": c, "pipeline": p, "server": n, "rounds": [round(x["rps"]) for x in v],
             "other_cores": [x["other_cores"] for x in v],
             **{k: med([x[k] for x in v]) for k in ("rps", "p50", "p99", "p99.9")}} for (t, op, c, p, n), v in runs.items()]
    memory = {n: dict(zip(("empty_mib", "loaded_mib", "peak_mib"), (round(med(c)) for c in zip(*v)))) for n, v in mem.items()}
    garnet = os.environ.get("GARNET")
    env = {"date": time.strftime("%Y-%m-%d"), "cpu": sh("sysctl", "-n", "machdep.cpu.brand_string") or next((l.split(":")[1].strip() for l in sh("lscpu").splitlines() if l.startswith("Model name")), platform.machine()),
           "cores": ncpu, "power": power or "ok", "os": platform.platform(), "load_average": [round(x, 1) for x in os.getloadavg()],
           "redblood_commit": sh("git", "-C", ROOT, "rev-parse", "--short", "HEAD"), "blood": sh(shutil.which("blood") or os.path.expanduser("~/.blood/bin/blood"), "-V"),
           "garnet": os.environ.get("GARNET_VERSION") or (sh("git", "-C", os.path.dirname(garnet), "rev-parse", "--short", "HEAD") if garnet else ""),
           "valkey": sh(shutil.which("valkey-server") or "redis-server", "--version"), "tool": sh(tool, "--version"),
           "commands": {k: " ".join([os.path.basename(v[0])] + v[1:]) for k, v in svs.items()}, "args": vars(a) | {"out": None}}
    noisy = sum(x > a.max_other for row in rows for x in row["other_cores"])
    os.makedirs(a.out, exist_ok=True)
    json.dump({"env": env, "memory": memory, "results": rows}, open(os.path.join(a.out, "latest.json"), "w"), indent=1)

    ratio = lambda x: x["rps"] / max(y["rps"] for y in rows if y["server"].startswith("Garnet") and all(y[k] == x[k] for k in ("tool", "op", "clients", "pipeline")))
    vs = "Garnet" in names
    md = []
    for t, cases in (("redis-benchmark", [(op, c, p) for op in ("GET", "SET") for c, p, _ in CASES]),
                     ("client.c", [(op.upper(), 1 if p == 1 else a.client_threads, p) for op, p in OWN])):
        md += ["", f"With {t}:", "", "| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms |" + (" vs Garnet |" if vs else ""), "| :-- | :-- | --: | --: | --: | --: |" + (" --: |" if vs else "")]
        for op, c, p in cases:
            for n in names:
                x = next(x for x in rows if (x["tool"], x["op"], x["clients"], x["pipeline"], x["server"]) == (t, op, c, p, n))
                md.append(f"| {op}, {c} client{'s' * (c > 1)}, {'no batching' if p == 1 else f'batches of {p}'} | {n} | {x['rps']:,.0f} | {x['p50']:.3f} | {x['p99']:.3f} | {x['p99.9']:.3f} |" + (f" {ratio(x):.2f}x |" if vs else ""))
    md += ["", f"| Server | RSS empty | RSS with {a.keys:,} keys of {a.size} B | Peak RSS |", "| :-- | --: | --: | --: |"]
    md += [f"| {n} | {m['empty_mib']} MiB | {m['loaded_mib']} MiB | {m['peak_mib']} MiB |" for n, m in memory.items()]
    if noisy or power:
        md += ["", f"**Not a clean run:** other programs were busy during {noisy} of {sum(len(row['rounds']) for row in rows)} measurements. Power: {power or 'ok'}."]
    open(os.path.join(a.out, "latest.md"), "w").write("\n".join(md).lstrip() + "\n")
    print("\n" + "\n".join(md))


if __name__ == "__main__":
    main()
