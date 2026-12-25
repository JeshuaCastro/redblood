#!/usr/bin/env python3
"""Draws bench/results/latest.json as bench/results/throughput.svg (standard library only)."""
import json, os

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "results")
COLOR = {"Redblood": "#257de0", "Garnet": "#f47230", "Valkey": "#00b894", "Redis": "#00b894"}
W, H, PAD = 1200, 675, 48


def short(n):
    return f"{n / 1e6:.2f}M" if n >= 1e6 else f"{n / 1e3:.0f}K"


def main():
    d = json.load(open(os.path.join(HERE, "latest.json")))
    env, rows = d["env"], d["results"]
    names = list(dict.fromkeys(r["server"] for r in rows))
    cases = [(c, p) for c, p in dict.fromkeys((r["clients"], r["pipeline"]) for r in rows) if c > 1]
    get = lambda op, c, p, n: next(r for r in rows if (r["op"], r["clients"], r["pipeline"], r["server"]) == (op, c, p, n))
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" font-family="-apple-system, Segoe UI, Helvetica, Arial, sans-serif">',
         f'<rect width="{W}" height="{H}" fill="#ffffff"/>',
         f'<text x="{PAD}" y="58" font-size="28" font-weight="600" fill="#191919">Requests per second, 50 clients on one machine</text>',
         f'<text x="{PAD}" y="86" font-size="16" fill="#666666">Median of {env["args"]["rounds"]} rounds, higher is better. Each panel has its own scale. {env["cpu"]}, {env["args"]["threads"]} server threads, {env["args"]["size"]}-byte values, no persistence.</text>']
    gap, label = 44, 74
    pw = (W - 2 * PAD - gap * (len(cases) - 1)) / len(cases)
    for ri, op in enumerate(("GET", "SET")):
        for ci, (c, p) in enumerate(cases):
            x, y = PAD + ci * (pw + gap), 136 + ri * 250
            top = max(get(op, c, p, n)["rps"] for n in names)
            o.append(f'<text x="{x:.0f}" y="{y}" font-size="18" font-weight="600" fill="#191919">{op}, {"no pipelining" if p == 1 else f"pipeline of {p}"}</text>')
            room = pw - label - 70
            for i, n in enumerate(names):
                v, by = get(op, c, p, n)["rps"], y + 26 + i * 52
                w = max(4, room * v / top)
                o.append(f'<text x="{x:.0f}" y="{by + 17}" font-size="15" fill="#191919">{n}</text>')
                o.append(f'<path d="M{x + label:.1f} {by} h{w - 4:.1f} a4 4 0 0 1 4 4 v16 a4 4 0 0 1 -4 4 h-{w - 4:.1f} z" fill="{COLOR[n]}"/>')
                o.append(f'<text x="{x + label + w + 8:.1f}" y="{by + 17}" font-size="15" font-weight="600" fill="#191919">{short(v)}</text>')
            o.append(f'<line x1="{x + label:.1f}" x2="{x + label:.1f}" y1="{y + 18}" y2="{y + 26 + len(names) * 52 - 20}" stroke="#d9d9d9"/>')
    o.append(f'<text x="{PAD}" y="{H - 26}" font-size="14" fill="#666666">redis-benchmark on the same machine as the server. Reproduce with python3 bench/run.py. {env["date"]}</text></svg>')
    open(os.path.join(HERE, "throughput.svg"), "w").write("\n".join(o) + "\n")


if __name__ == "__main__":
    main()
