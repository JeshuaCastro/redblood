#!/usr/bin/env python3
"""Draws a results file from bench/run.py as an SVG (standard library only).

    python3 bench/chart.py [results.json]      # writes results.svg next to it

Shows every workload bench/client.c ran, so none can be left out for looking bad.
"""
import json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
COLOR = {"Redblood": "#257de0", "Garnet": "#f47230", "Valkey": "#00b894", "Redis": "#00b894"}
W, H, PAD, COLS = 1200, 675, 48, 4


def short(n):
    return f"{n / 1e6:.1f}M" if n >= 1e6 else f"{n / 1e3:.0f}K"


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "results", "latest.json")
    d = json.load(open(path))
    env = d["env"]
    rows = [r for r in d["results"] if r["tool"] == "client.c" and (r["server"] in COLOR or r["server"].startswith("Garnet"))]
    names = [n for n in COLOR if any(r["server"] == n for r in rows)]
    cases = list(dict.fromkeys((r["op"], r["clients"], r["pipeline"]) for r in rows))
    clients = max(c for _, c, _ in cases)
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" font-family="-apple-system, Segoe UI, Helvetica, Arial, sans-serif">',
         f'<rect width="{W}" height="{H}" fill="#ffffff"/>',
         f'<text x="{PAD}" y="58" font-size="28" font-weight="600" fill="#191919">Requests per second by batch size</text>',
         f'<text x="{PAD}" y="86" font-size="16" fill="#666666">Higher is better; each panel has its own scale. Median of {env["args"]["rounds"]} rounds, {env["args"]["size"]}-byte values. '
         f'Batches use {clients} client{"s" * (clients > 1)}. Garnet: the faster of two setups.</text>']
    gap, label = 32, 74
    pw = (W - 2 * PAD - gap * (COLS - 1)) / COLS
    for i, (op, c, p) in enumerate(cases):
        x, y = PAD + (i % COLS) * (pw + gap), 136 + (i // COLS) * 250
        rps = {}
        for q in rows:
            if (q["op"], q["clients"], q["pipeline"]) == (op, c, p):
                n = q["server"].split(",")[0]
                rps[n] = max(rps.get(n, 0), q["rps"])
        room = pw - label - 58
        o.append(f'<text x="{x:.0f}" y="{y}" font-size="17" font-weight="600" fill="#191919">{op}, {"one at a time" if p == 1 else f"batches of {p:,}"}</text>')
        for j, n in enumerate(names):
            w, by = max(4, room * rps[n] / max(rps.values())), y + 26 + j * 52
            o.append(f'<text x="{x:.0f}" y="{by + 17}" font-size="15" fill="#191919">{n}</text>')
            o.append(f'<path d="M{x + label:.1f} {by} h{w - 4:.1f} a4 4 0 0 1 4 4 v16 a4 4 0 0 1 -4 4 h-{w - 4:.1f} z" fill="{COLOR[n]}"/>')
            o.append(f'<text x="{x + label + w + 7:.1f}" y="{by + 17}" font-size="15" font-weight="600" fill="#191919">{short(rps[n])}</text>')
        o.append(f'<line x1="{x + label:.1f}" x2="{x + label:.1f}" y1="{y + 18}" y2="{y + 26 + len(names) * 52 - 20}" stroke="#d9d9d9"/>')
    o.append(f'<text x="{PAD}" y="{H - 26}" font-size="14" fill="#666666">{env["cpu"]}, {env["cores"]} cores shared by server and client, {env["args"]["threads"]} server threads, no persistence. {env["date"]}. Reproduce: python3 bench/run.py</text></svg>')
    open(os.path.splitext(path)[0] + ".svg", "w").write("\n".join(o) + "\n")


if __name__ == "__main__":
    main()
