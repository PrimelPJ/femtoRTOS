#!/usr/bin/env python3
"""
femtoRTOS trace viewer
Reads a trace.csv file produced by femto_dump_trace() and renders
a Gantt-style scheduling timeline as an SVG.

Usage:
    python3 tools/trace_viewer.py trace.csv

Output:
    trace.svg  (open in any browser)
"""

import csv
import sys
import os
from collections import defaultdict

# ── config ────────────────────────────────────────────────────────────────────

COLORS = [
    "#5b8fff", "#22d3a0", "#f5a623", "#f0556a",
    "#b388ff", "#4dd0e1", "#ffb74d", "#aed581",
]

ROW_HEIGHT  = 36
ROW_GAP     = 8
LEFT_PAD    = 120
TOP_PAD     = 60
TICK_WIDTH  = 4    # pixels per tick
MIN_BAR_W   = 2

# ── parse ─────────────────────────────────────────────────────────────────────

def parse(path):
    events = []
    with open(path) as f:
        for row in csv.DictReader(f):
            events.append({
                "tick":    int(row["tick"]),
                "event":   row["event"].strip(),
                "task_id": int(row["task_id"]),
                "detail":  row["detail"].strip(),
            })
    return events


def build_intervals(events):
    """Convert TASK_SWITCH events into (task_id, name, start, end) intervals."""
    intervals  = []
    task_names = {}
    running    = {}   # task_id -> start_tick

    for e in events:
        tid  = e["task_id"]
        name = e["detail"] if e["detail"] else f"task-{tid}"
        task_names[tid] = name

        if e["event"] == "TASK_SWITCH":
            # End previous running task for this task_id (if any)
            if tid in running:
                intervals.append((tid, task_names[tid],
                                   running[tid], e["tick"]))
            running[tid] = e["tick"]

        elif e["event"] == "TASK_SLEEP":
            if tid in running:
                intervals.append((tid, task_names[tid],
                                   running.pop(tid), e["tick"]))

    # Close any still-running tasks at the last tick
    if events:
        last_tick = events[-1]["tick"]
        for tid, start in running.items():
            intervals.append((tid, task_names[tid], start, last_tick))

    return intervals, task_names


# ── render ────────────────────────────────────────────────────────────────────

def render(intervals, task_names, out_path):
    if not intervals:
        print("No TASK_SWITCH events found in trace.")
        return

    task_ids  = sorted(set(i[0] for i in intervals))
    row_index = {tid: i for i, tid in enumerate(task_ids)}
    max_tick  = max(i[3] for i in intervals)
    min_tick  = min(i[2] for i in intervals)

    W = LEFT_PAD + (max_tick - min_tick) * TICK_WIDTH + 40
    H = TOP_PAD + len(task_ids) * (ROW_HEIGHT + ROW_GAP) + 60

    lines = []
    lines.append(f'<svg xmlns="http://www.w3.org/2000/svg" '
                 f'width="{W}" height="{H}" '
                 f'style="background:#080a0f;font-family:\'JetBrains Mono\','
                 f'\'Courier New\',monospace">')

    # Title
    lines.append(f'<text x="{LEFT_PAD}" y="28" '
                 f'fill="#d8e0f5" font-size="14" font-weight="600">'
                 f'femtoRTOS -- scheduling trace</text>')

    # Task labels + row backgrounds
    for tid in task_ids:
        row = row_index[tid]
        y   = TOP_PAD + row * (ROW_HEIGHT + ROW_GAP)
        color = COLORS[tid % len(COLORS)]

        lines.append(f'<rect x="{LEFT_PAD}" y="{y}" '
                     f'width="{W - LEFT_PAD - 20}" height="{ROW_HEIGHT}" '
                     f'rx="3" fill="#0e1117"/>')

        name = task_names.get(tid, f"task-{tid}")
        lines.append(f'<text x="{LEFT_PAD - 8}" y="{y + ROW_HEIGHT//2 + 5}" '
                     f'fill="{color}" font-size="11" text-anchor="end">'
                     f'{name}</text>')

    # Bars
    for (tid, name, start, end) in intervals:
        row   = row_index[tid]
        y     = TOP_PAD + row * (ROW_HEIGHT + ROW_GAP)
        x     = LEFT_PAD + (start - min_tick) * TICK_WIDTH
        w     = max(MIN_BAR_W, (end - start) * TICK_WIDTH)
        color = COLORS[tid % len(COLORS)]

        lines.append(f'<rect x="{x}" y="{y + 3}" '
                     f'width="{w}" height="{ROW_HEIGHT - 6}" '
                     f'rx="2" fill="{color}" opacity="0.85">')
        lines.append(f'  <title>{name} ticks {start}-{end}</title>')
        lines.append(f'</rect>')

    # Tick ruler
    ruler_y = H - 30
    for tick in range(min_tick, max_tick + 1, max(1, (max_tick - min_tick) // 20)):
        x = LEFT_PAD + (tick - min_tick) * TICK_WIDTH
        lines.append(f'<line x1="{x}" y1="{TOP_PAD}" x2="{x}" y2="{ruler_y}" '
                     f'stroke="#1e2540" stroke-width="1"/>')
        lines.append(f'<text x="{x}" y="{ruler_y + 14}" '
                     f'fill="#3a4270" font-size="9" text-anchor="middle">'
                     f'{tick}</text>')

    lines.append("</svg>")

    with open(out_path, "w") as f:
        f.write("\n".join(lines))

    print(f"Trace visualisation written to {out_path}")
    print(f"  Tasks:     {len(task_ids)}")
    print(f"  Intervals: {len(intervals)}")
    print(f"  Tick span: {min_tick} - {max_tick}")


# ── main ──────────────────────────────────────────────────────────────────────

def main():
    if len(sys.argv) < 2:
        print("usage: python3 tools/trace_viewer.py <trace.csv>")
        sys.exit(1)

    csv_path = sys.argv[1]
    out_path = os.path.splitext(csv_path)[0] + ".svg"

    events             = parse(csv_path)
    intervals, names   = build_intervals(events)
    render(intervals, names, out_path)


if __name__ == "__main__":
    main()
