#!/usr/bin/env python3
"""Sums up a RECOMP_GPU_DRAW_CENSUS file: how much of the world can be matched
between frames, which temporal upscaling needs (docs/NEXTSTEPS.md, B-U, U6)."""

import argparse
from collections import defaultdict
import csv
from pathlib import Path
import sys


MATCHES = ("one", "order", "count", "shape", "none")
MEANING = {
    "one": "found, the only one of its kind",
    "order": "found, by the order drawn",
    "count": "several alike, and not as many as before",
    "shape": "found, but its vertices changed",
    "none": "not in the frame before",
}
# These can get exact motion vectors.
MATCHED = ("one", "order")


def read(path):
    """The rows by frame, for the main picture. A torn last line is dropped."""
    frames = defaultdict(list)
    sizes = defaultdict(float)
    with Path(path).open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            if None in row.values() or None in row:
                continue
            for name in ("flip", "t_us", "flips", "hash_us", "still", "draws", "vertices",
                         "pixels", "unknown"):
                row[name] = int(row[name])
            frames[row["flip"]].append(row)
            if row["kind"] == "solid":
                sizes[row["target"]] += row["pixels"]
    if not sizes:
        raise ValueError("the file holds no frame with solid draws")
    main = max(sizes, key=sizes.get)
    return main, list(frames.values())


def share(part, whole):
    return f"{100 * part / whole:5.1f}%" if whole else "     -"


def total(rows, field, **wanted):
    return sum(row[field] for row in rows
               if all(row[name] in value if isinstance(value, tuple) else row[name] == value
                      for name, value in wanted.items()))


def percentile(values, part):
    values = sorted(values)
    return values[min(len(values) - 1, int(len(values) * part))]


def summary(path, seconds=10):
    main, frames = read(path)
    # The first frame has nothing before it.
    frames = frames[1:]
    if not frames:
        raise ValueError("the file holds only one frame")
    rows = [row for frame in frames for row in frame if row["target"] == main]
    count = len(frames)
    width, height = map(int, main.split("x"))
    screen = width * height * count
    start, end = frames[0][0]["t_us"], frames[-1][0]["t_us"]
    flips = sum(frame[0]["flips"] for frame in frames)
    hashes = [frame[0]["hash_us"] / 1000 for frame in frames]
    solid = [row for row in rows if row["kind"] == "solid"]
    draws, pixels = total(solid, "draws"), total(solid, "pixels")
    lines = [
        f"{count} frames in {(end - start) / 1e6:.1f} s, {flips / count:.2f} flips each, "
        f"into {main}",
        f"Hashing: {percentile(hashes, 0.5):.2f} ms per frame in the middle, "
        f"{percentile(hashes, 0.95):.2f} ms at the 95th percentile",
        "",
        f"Solid draws: {draws / count:.0f} per frame",
        "           draws   pixels",
    ]
    for match in MATCHES:
        lines.append(f"  {match:6} {share(total(solid, 'draws', match=match), draws)}  "
                     f"{share(total(solid, 'pixels', match=match), pixels)}   {MEANING[match]}")
    still = total(solid, "pixels", match=MATCHED, still=1)
    lines.append(f"  Of all solid pixels, {share(still, pixels).strip()} are matched and did not move.")
    unknown = total(solid, "unknown")
    if unknown:
        lines.append(f"  {unknown} solid draws have no pixel count.")
    lines += ["", "Everything else, per frame:"]
    for kind in ("blended", "flat", "hidden", "cpu", "screen"):
        lines.append(f"  {kind:8} {total(rows, 'draws', kind=kind) / count:6.0f} draws, "
                     f"{share(total(rows, 'pixels', kind=kind), screen).strip()} of the screen")
    if total(rows, "draws", kind="blended"):
        blended = total(rows, "draws", kind="blended")
        lines.append(f"  Blended draws that are matched: "
                     f"{share(total(rows, 'draws', kind='blended', match=MATCHED), blended).strip()}")
    lines += ["", f"Every {seconds:g} s (solid pixels matched, of those moving, blended share of the screen):"]
    parts = defaultdict(list)
    for frame in frames:
        parts[int((frame[0]["t_us"] - start) / 1e6 // seconds)].append(frame)
    for part, group in sorted(parts.items()):
        rows = [row for frame in group for row in frame if row["target"] == main]
        all_pixels = total(rows, "pixels", kind="solid")
        matched = total(rows, "pixels", kind="solid", match=MATCHED)
        moving = total(rows, "pixels", kind="solid", match=MATCHED, still=0)
        lines.append(f"  {part * seconds:6g} s  {len(group):5} frames  {share(matched, all_pixels)}  "
                     f"{share(moving, matched)}  "
                     f"{share(total(rows, 'pixels', kind='blended'), width * height * len(group))}")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file")
    parser.add_argument("--seconds", type=float, default=10, help="length of the parts (default 10)")
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds must be above 0")
    try:
        print(summary(args.file, args.seconds))
    except (OSError, ValueError) as error:
        sys.exit(f"{args.file}: {error}")


if __name__ == "__main__":
    main()
