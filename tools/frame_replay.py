#!/usr/bin/env python3
"""Replay recorded frames on each renderer and compare the pictures.

A recording (nv2a_frame_record.h in the toolkit) holds everything the GPU read
for a frame, so the CPU, Direct3D 11 and Vulkan renderers draw it from exactly
the same input. At 480p the CPU renderer is the reference. At a higher scale,
which it does not have, Direct3D 11 is the reference for Vulkan.

Recordings and pictures hold the game's assets: keep both local. Without
--out the pictures go into a folder named "compare" beside the recordings.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from PIL import Image, ImageChops, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import launcher  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "build" / "smoke" / "Release" / "bruteforce_frame_replay.exe"
XBE = ROOT / ".deps" / "xboxrecomp" / "tools" / "conformance" / "test.xbe"


def environment(renderer, scale, device=None, settings=None, base=None):
    """What the launcher gives the game for these settings, less the window."""
    base = os.environ if base is None else base
    env = {key: value for key, value in base.items()
           if not key.upper().startswith(("RECOMP_", "BRUTEFORCE_"))}
    values = dict(settings or {})
    values.update({"renderer": renderer, "resolution": scale})
    env = launcher.game_environment(values, env)
    # Vertex shaders are compiled before the draw that needs them: a replay is
    # over before a worker would have them ready.
    env["RECOMP_GPU_VSH_SYNC"] = "1"
    env["RECOMP_GPU_PSCACHE"] = "0"
    if renderer == "vulkan":
        env["RECOMP_VULKAN_PRESENT"] = "0"
        if device is not None:
            env["RECOMP_VULKAN_DEVICE"] = str(device)
    return env


def replay(recording, prefix, env, *options, exe=None, timeout=600):
    """Run one replay. Returns its output; raises RuntimeError if it failed."""
    result = subprocess.run(
        [str(exe or EXE), str(XBE), str(recording), str(prefix), *map(str, options)],
        env=env, capture_output=True, text=True, encoding="utf-8", errors="replace",
        timeout=timeout, check=False)
    Path(f"{prefix}.log").write_text(result.stdout + result.stderr, encoding="utf-8")
    if result.returncode:
        raise RuntimeError(f"{Path(prefix).name}: exit {result.returncode}\n"
                           + result.stderr[-1500:])
    return result.stdout


def difference(reference, candidate):
    """The largest channel difference of each pixel, as a gray picture."""
    if reference.size != candidate.size:
        raise ValueError(f"sizes differ: {reference.size} and {candidate.size}")
    red, green, blue = ImageChops.difference(reference, candidate).split()
    return ImageChops.lighter(ImageChops.lighter(red, green), blue)


def measure(reference, candidate):
    gray = difference(reference, candidate)
    counts = gray.histogram()
    total = sum(counts)
    over = gray.point(lambda value: 255 if value > 8 else 0)
    cells = over.reduce(16)
    places = sorted(((value, index % cells.width * 16, index // cells.width * 16)
                     for index, value in enumerate(cells.tobytes()) if value), reverse=True)
    return {
        "size": list(gray.size),
        "max": max(value for value, count in enumerate(counts) if count),
        "mean": round(sum(value * count for value, count in enumerate(counts)) / total, 4),
        "over_2": sum(counts[3:]),
        "over_8": sum(counts[9:]),
        "over_32": sum(counts[33:]),
        "percent_over_8": round(100 * sum(counts[9:]) / total, 4),
        "where": [[x, y] for _, x, y in places[:12]],
    }


def sheet(path, pictures, height=480):
    """Labeled pictures beside each other."""
    thumbs = []
    for label, picture in pictures:
        width = round(picture.width * height / picture.height)
        thumbs.append((label, picture.convert("RGB").resize((width, height))))
    out = Image.new("RGB", (sum(p.width for _, p in thumbs), height + 16), "black")
    draw, x = ImageDraw.Draw(out), 0
    for label, picture in thumbs:
        out.paste(picture, (x, 16))
        draw.text((x + 4, 2), label, fill="white")
        x += picture.width
    out.save(path)


def compare_recording(recording, out, variants, settings=None, passes=1, exe=None):
    """Replay one recording on every variant. Returns {comparison: measure}."""
    folder = Path(out) / Path(recording).stem
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.bmp"):        # a stale picture must not be compared
        old.unlink()
    frames = 0
    for name, renderer, scale, device in variants:
        text = replay(recording, folder / name, environment(renderer, scale, device, settings),
                      "--passes", passes, exe=exe)
        frames = len(re.findall(r"^frame \d+ pass 0:", text, re.MULTILINE))
    results = {}
    scales = dict.fromkeys(scale for _, _, scale, _ in variants)
    for scale in scales:
        at_scale = [v for v in variants if v[2] == scale]
        suffix = "" if scale == "1" else "-full"
        for frame in range(frames):
            opened = {}
            for name, *_ in at_scale:
                path = folder / f"{name}-{frame}{suffix}.bmp"
                if not path.exists():       # a movie's frame, which is never scaled
                    path = folder / f"{name}-{frame}.bmp"
                with Image.open(path) as picture:
                    opened[name] = picture.convert("RGB")
            names = list(opened)
            pictures = [(name, opened[name]) for name in names]
            for index, reference in enumerate(names):
                for candidate in names[index + 1:]:
                    key = f"{candidate} against {reference}"
                    results[f"{key}, frame {frame}"] = measure(
                        opened[reference], opened[candidate])
                    if not index:
                        gray = difference(opened[reference], opened[candidate])
                        pictures.append((f"{key}, x8", gray.point(
                            lambda value: min(255, value * 8))))
            sheet(folder / f"sheet-x{scale}-{frame}.png", pictures)
            for name in names:          # a second pass has warm caches, and no excuse
                for again in range(1, passes):
                    other = folder / f"{name}-{frame}-pass{again}{suffix}.bmp"
                    if other.exists() and other.read_bytes() != (
                            folder / f"{name}-{frame}{suffix}.bmp").read_bytes():
                        results[f"{name} pass {again}, frame {frame}"] = "differs from pass 0"
    return results


def make_variants(scales, devices):
    variants = []
    for scale in scales:
        if scale == "1":
            variants.append(("cpu", "cpu", "1", None))
        variants.append((f"d3d11-x{scale}", "d3d11", scale, None))
        for device in devices:
            variants.append((f"vulkan{device}-x{scale}", "vulkan", scale, device))
    return variants


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("recordings", nargs="+", type=Path,
                        help="recordings (.nv2a) or folders of them")
    parser.add_argument("--out", type=Path, help="where the pictures go")
    parser.add_argument("--scales", nargs="+", default=["1", "4.5"],
                        help="render scales, as the launcher names them (default: 1 4.5)")
    parser.add_argument("--devices", nargs="+", type=int, default=[0],
                        help="Vulkan device numbers (default: 0)")
    parser.add_argument("--passes", type=int, default=1,
                        help="replay each recording this often in one process (default: 1)")
    parser.add_argument("--jobs", type=int, default=3, help="recordings at a time (default: 3)")
    parser.add_argument("--set", nargs="*", default=[], metavar="OPTION=VALUE",
                        help="launcher settings that differ from the defaults")
    args = parser.parse_args(argv)
    recordings = []
    for path in args.recordings:
        recordings.extend(sorted(path.glob("*.nv2a")) if path.is_dir() else [path])
    if not recordings:
        parser.error("no recordings")
    out = args.out or recordings[0].parent / "compare"
    settings = dict(item.split("=", 1) for item in args.set)
    variants = make_variants(args.scales, args.devices)
    failed = 0
    summary = {}

    def one(recording):
        try:
            return compare_recording(recording, out, variants, settings, args.passes)
        except (RuntimeError, OSError, ValueError, subprocess.TimeoutExpired) as exc:
            return exc

    with ThreadPoolExecutor(args.jobs) as pool:
        for recording, results in zip(recordings, pool.map(one, recordings)):
            if isinstance(results, Exception):
                print(f"{recording.stem}: FAILED: {results}", flush=True)
                failed += 1
                continue
            summary[recording.stem] = results
            print(recording.stem)
            for key, found in results.items():
                if isinstance(found, str):
                    print(f"  {key}: {found}")
                    failed += 1
                else:
                    print(f"  {key}: max {found['max']}, mean {found['mean']},"
                          f" over 8: {found['over_8']} ({found['percent_over_8']}%)"
                          f" {found['where'][:3] if found['over_8'] else ''}", flush=True)
    out.mkdir(parents=True, exist_ok=True)
    (out / "summary.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
