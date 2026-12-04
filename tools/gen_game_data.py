#!/usr/bin/env python3
"""Generate include/charts.h and include/frame_plan.h from the team's video
and audio headers.  Run from the repo root:  python tools/gen_game_data.py

charts.h      -- when each arrow reaches the receptors (found by tracking the
                 red arrows in the video frames), so the game can score hits.
frame_plan.h  -- which video frames to keep so video + audio fit in the
                 16 MB flash.  Dropped frames just hold the previous one.
Needs numpy.
"""
import re, sys, math
import numpy as np
from pathlib import Path

INC = Path("include")
SONGS = [  # ANIM number, name, frames header, audio header, samples-count macro
    (1, "easy",   "easy_frames.h",   "easy_audio.h",   "EASY_SAMPLES_COUNT"),
    (2, "medium", "medium_frames.h", "medium_audio.h", "MEDIUM_SAMPLES_COUNT"),
    (3, "hard",   "hard_frames.h",   "hard_audio.h",   "HARD_SAMPLES_COUNT"),
]
FRAME_BYTES = 120 * 160 * 2
FLASH_BYTES = 16 * 1024 * 1024
RESERVE = 400_000            # code, fonts, stack, safety margin
FPS = 7.5                    # video frame rate (frames / audio length)
LANES = {"LEFT": (12, 32), "DOWN": (38, 60), "UP": (66, 88), "RIGHT": (94, 120)}
LANE_ENUM = {"LEFT": "LANE_LEFT", "DOWN": "LANE_DOWN", "UP": "LANE_UP", "RIGHT": "LANE_RIGHT"}
SPEED = 5.3                  # arrow scroll speed, px per video frame
RECEPTOR_Y = 17.0            # row where an arrow lines up with its receptor


def load_frames(path):
    pat = re.compile(r"static const uint8_t frame_(\d+)\[")
    hx = re.compile(r"0x([0-9a-fA-F]{2})")
    frames, cur, buf = [], None, []
    with open(path) as f:
        for line in f:
            m = pat.search(line)
            if m:
                if cur is not None:
                    frames.append(np.array(buf, dtype=np.uint8))
                cur, buf = int(m.group(1)), []
            elif cur is not None and "0x" in line:
                buf.extend(int(h, 16) for h in hx.findall(line))
    if cur is not None:
        frames.append(np.array(buf, dtype=np.uint8))
    return frames


def red_mask(frame):
    v = frame.view("<u2").reshape(160, 120)
    r = ((v >> 11) & 31) << 3
    g = ((v >> 5) & 63) << 2
    b = (v & 31) << 3
    return (r > 170) & (g < 90) & (b < 90)


def runs(mask):
    rows = mask.sum(1) >= 4
    out, start = [], None
    for y, v in enumerate(rows):
        if v and start is None:
            start = y
        if not v and start is not None:
            if y - start >= 6:                    # ignore specks
                out.append((start + y - 1) / 2)
            start = None
    if start is not None and len(rows) - start >= 6:
        out.append((start + len(rows) - 1) / 2)
    return out


def extract_chart(frames):
    per = {lane: [runs(red_mask(fr)[:, x0:x1]) for fr in frames] for lane, (x0, x1) in LANES.items()}
    events = []
    for lane, blobs in per.items():
        n = len(blobs)
        for f in range(n):
            for y in blobs[f]:
                if y > 28 or y < 8:
                    continue
                nxt = blobs[f + 1] if f + 1 < n else []
                if any(y - 9 <= y2 <= y - 2.5 for y2 in nxt):
                    continue                      # still travelling up
                prv = blobs[f - 1] if f > 0 else []
                if f > 0 and not any(y + 2 <= y2 <= y + 10 for y2 in prv):
                    continue                      # not a real arrow track
                events.append(((f + (y - RECEPTOR_Y) / SPEED) * 1000 / FPS, lane))
    events.sort()
    out, last = [], {}
    for t, lane in events:                        # merge double sightings
        if lane in last and t - last[lane] < 200:
            continue
        out.append((int(round(t)), lane))
        last[lane] = t
    return out


def main():
    charts, plans = [], []
    for anim, name, fh, ah, macro in SONGS:
        print(f"{name}: reading {fh} ...", flush=True)
        frames = load_frames(INC / fh)
        n = len(frames)
        text = (INC / ah).read_text()
        samples = int(re.search(rf"#define {macro} (\d+)", text).group(1))
        need = n * FRAME_BYTES + samples * 2 + RESERVE
        drop = max(0, math.ceil((need - FLASH_BYTES) / FRAME_BYTES))
        # drop frames evenly (never frame 0 or the last one)
        dropped = set()
        if drop:
            step = (n - 2) / (drop + 1)
            dropped = {1 + int(round(step * (k + 1) - 1)) for k in range(drop)}
        plan, last_kept = [], 0
        for i in range(n):
            if i in dropped:
                plan.append(last_kept)
            else:
                plan.append(i)
                last_kept = i
        kept = len(set(plan))
        print(f"  {n} frames, {samples} samples, dropping {len(dropped)} -> "
              f"{(kept * FRAME_BYTES + samples * 2) / 1e6:.2f} MB of data")
        chart = extract_chart(frames)
        print(f"  {len(chart)} notes")
        charts.append((anim, name, chart))
        plans.append((anim, name, plan))

    with open(INC / "charts.h", "w") as f:
        f.write("// GENERATED by tools/gen_game_data.py -- do not edit by hand.\n"
                "// Time (ms from the start of the song) at which each arrow lines up\n"
                "// with its receptor, found by tracking the arrows in the video frames.\n"
                "#pragma once\n#include <stdint.h>\n#include \"game_types.h\"\n\n"
                "typedef struct { uint32_t ms; uint8_t lane; } ChartNote;\n\n")
        for i, (anim, name, chart) in enumerate(charts):
            f.write(f"#{'if' if i == 0 else 'elif'} ANIM == {anim}\n")
            f.write(f"static const ChartNote g_chart[] = {{\n")
            for k in range(0, len(chart), 4):
                f.write("    " + " ".join(f"{{{t}, {LANE_ENUM[l]}}}," for t, l in chart[k:k + 4]) + "\n")
            f.write(f"}};\n#define CHART_LEN {len(chart)}\n")
        f.write("#endif\n")

    with open(INC / "frame_plan.h", "w") as f:
        f.write("// GENERATED by tools/gen_game_data.py -- do not edit by hand.\n"
                "// Include ONLY from video.c, after the frames header.  Entry i is the\n"
                "// picture shown during video frame i.  Frames dropped to make flash\n"
                "// room repeat the frame before them, so the linker discards them.\n")
        for i, (anim, name, plan) in enumerate(plans):
            f.write(f"#{'if' if i == 0 else 'elif'} ANIM == {anim}\n")
            f.write("static const uint8_t *const g_play_frames[] = {\n")
            for k in range(0, len(plan), 8):
                f.write("    " + ", ".join(f"frame_{p}" for p in plan[k:k + 8]) + ",\n")
            f.write(f"}};\n#define PLAY_NUM_FRAMES {len(plan)}u\n")
        f.write("#endif\n")


if __name__ == "__main__":
    main()
