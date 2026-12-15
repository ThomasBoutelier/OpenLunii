# SPDX-License-Identifier: GPL-3.0-only
"""Report compiler frames and direct-call paths for the measured targets."""
import argparse
from collections import defaultdict
from functools import lru_cache
import json
from pathlib import Path
import re


def call_paths(graphs):
    frames = {}
    calls = defaultdict(set)
    for graph in graphs:
        for line in graph.read_text().splitlines():
            node = re.search(r'node: \{ title: "([^"]+)" label: "(.*?)"', line)
            if node:
                size = re.search(r'\\n(\d+) bytes \(([^)]+)\)$', node[2])
                if size:
                    frames[node[1]] = (int(size[1]), size[2])
            edge = re.search(r'edge: \{ sourcename: "([^"]+)" targetname: "([^"]+)"', line)
            if edge:
                calls[edge[1]].add(edge[2])

    active = set()

    @lru_cache(maxsize=None)
    def walk(name):
        if name in active:
            return 0, [], {"recursion"}
        if name not in frames:
            reason = "indirect call" if name == "__indirect_call" else "external/unknown frame"
            return 0, [], {reason}
        size, kind = frames[name]
        unknown = set() if kind in ("static", "dynamic,bounded") else {"dynamic frame"}
        active.add(name)
        best, path = 0, []
        for child in sorted(calls[name]):
            depth, chain, reasons = walk(child)
            unknown.update(reasons)
            if depth > best:
                best, path = depth, chain
        active.remove(name)
        return size + best, [name] + path, unknown

    results = []
    for name in sorted(frames):
        depth, chain, reasons = walk(name)
        if reasons:
            results.append(f"{name}: unbounded ({', '.join(sorted(reasons))})")
        else:
            results.append(f"{name}: {depth} bytes via {' -> '.join(chain)}")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--budget", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("directories", type=Path, nargs="+")
    args = parser.parse_args()
    frames = []
    graphs = []
    for directory in args.directories:
        graphs.extend(directory.rglob("*.ci"))
        for data in directory.rglob("*.su"):
            for line in data.read_text().splitlines():
                name, size, kind = line.rsplit("\t", 2)
                frames.append((int(size), name, kind))
    if not frames:
        parser.error("no compiler stack records")
    frames.sort(reverse=True)
    limit = json.loads(args.budget.read_text())["single_frame_limit"]
    report = [f"{size:6}  {kind:18} {name}" for size, name, kind in frames]
    report += ["", "Direct-call paths (no interrupt or assembly allowance)"]
    report += call_paths(graphs) or ["Call graph unavailable"]
    args.output.write_text("\n".join(report) + "\n")
    size, name, _ = frames[0]
    print(f"Largest frame: {name} uses {size} bytes (limit {limit}); see {args.output}")
    return int(size > limit)


if __name__ == "__main__":
    raise SystemExit(main())
