"""A made-up recording replayed on each renderer (tests/frame_replay.c)."""

import os
from pathlib import Path
import struct
import sys

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import frame_replay  # noqa: E402
from PIL import Image  # noqa: E402

EXE = os.environ.get("BRUTEFORCE_TEST_FRAME_REPLAY")
VULKAN = os.environ.get("BRUTEFORCE_TEST_FRAME_REPLAY_VULKAN", "")
needs_exe = pytest.mark.skipif(
    not EXE, reason="set BRUTEFORCE_TEST_FRAME_REPLAY to the native replay program")

WIDTH, HEIGHT = 64, 48
COLOR, ZETA, TEXTURE, POSITIONS, COLORS = 0x10000, 0x20000, 0x30000, 0x40000, 0x41000
TEXCOORDS, BORDERED = 0x42000, 0x31000
MEMORY = 0x80000
REGISTERS, PROGRAM, CONSTANTS, LOAD, WRITE, WORDS, END = range(1, 8)


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def chunk(kind, data=b""):
    return struct.pack("<II", kind, len(data)) + data


def write(at, data):
    return chunk(WRITE, struct.pack("<I", at) + data)


def words(*pairs):
    return chunk(WORDS, b"".join(struct.pack("<II", *pair) for pair in pairs))


def rectangle(left, top, right, bottom, color, z=0.0, texels=None):
    """Six vertices in the arrays, and the draw."""
    corners = ((left, top), (right, top), (right, bottom),
               (left, top), (right, bottom), (left, bottom))
    data = b""
    if texels:
        low, high = texels
        data = write(TEXCOORDS, b"".join(
            struct.pack("<2f", high if x == right else low, high if y == bottom else low)
            for x, y in corners))
    return (data + write(POSITIONS, b"".join(struct.pack("<3f", x, y, z) for x, y in corners))
            + write(COLORS, struct.pack("<I", color) * 6)
            + words((0x17FC, 5), (0x1810, 5 << 24), (0x17FC, 0)))


def program():
    """oPos = v0 + c[90]; oD0 = c[91]."""
    code = [[0, 0, 0, 0], [0, 0, 0, 0]]

    def put(row, word, low, value):
        code[row][word] |= value << low

    for row in range(2):
        put(row, 1, 0, 0x1B)
        put(row, 2, 2, 0x1B)
        put(row, 3, 12, 0xF)
        put(row, 3, 11, 1)
        put(row, 1, 13, 90 + row)
    put(0, 1, 21, 3)            # add: A is v0, C is the constant
    put(0, 2, 26, 2)
    put(0, 3, 28, 3)
    put(1, 1, 21, 1)            # mov, to oD0
    put(1, 2, 26, 3)
    put(1, 3, 3, 3)
    put(1, 3, 0, 1)
    return b"".join(chunk(PROGRAM, struct.pack("<5I", 4 + row, *code[row])) for row in range(2))


def edge_cases(x_border, source_is_color, border):
    """The draws of test_edges_and_borders_match_the_cpu_renderer."""
    def blend(on):
        return words((0x0304, on), (0x0344, 1), (0x0348, 1))    # adds

    # Diagonals and edges through the centers of pixels, each drawn over black.
    body = blend(1)
    body += rectangle(0, 0, 16, 16, 0xFF103010)
    body += rectangle(18.5, 2.5, 30.5, 13.5, 0xFF301010)
    body += rectangle(30.5, 2.5, 20.5, 13.5, 0xFF101030)
    body += blend(0)
    # A 4x4 texture drawn from -2 to 6 texels, so that it ends halfway.
    body += write(BORDERED, struct.pack("<I", 0xFF2060C0) * 16)
    body += words((0x0288, 8), (0x1B00, BORDERED),
                  (0x1B04, 0x12 << 8 | 1 << 16 | 2 << 4 | (8 if source_is_color else 0)),
                  (0x1B08, x_border | 4 << 8), (0x1B10, 16 << 16), (0x1B14, 2 << 24 | 2 << 16),
                  (0x1B1C, 4 << 16 | 4), (0x1B24, border),
                  (0x1744, TEXCOORDS), (0x1784, 2 | 2 << 4 | 8 << 8))
    return body + rectangle(0, 20, 24, 44, 0, texels=(-2.0, 6.0))


def recording(path, frames=2, cut=0, draws=None):
    identity = [1.0 if row == column else 0.0 for row in range(4) for column in range(4)]
    state = [
        (0x0208, 0x0128), (0x0200, WIDTH << 16), (0x0204, HEIGHT << 16),
        (0x020C, (WIDTH * 4) << 16 | WIDTH * 4), (0x0210, COLOR), (0x0214, ZETA),
        *[(0x0680 + 4 * index, bits(value)) for index, value in enumerate(identity)],
        (0x1E94, 0), (0x1720, POSITIONS), (0x1760, 2 | 3 << 4 | 12 << 8),
        (0x172C, COLORS), (0x176C, 0 | 4 << 4 | 4 << 8),
        (0x1B00, TEXTURE), (0x1B04, 0x12 << 8 | 1 << 16), (0x1B08, 3 | 3 << 8),
        (0x1B0C, 1 << 30), (0x1B10, 32 << 16), (0x1B14, 1 << 24 | 1 << 16),
        (0x1B1C, 8 << 16 | 8), (0x1E60, 0), (0x1E70, 1), (0x0288, 4), (0x028C, 0x20 << 8),
        (0x0358, 0x01010101), (0x1EA0, 4), (0x0344, 1), (0x0348, 0), (0x0350, 0x8006),
        (0x0354, 0x207), (0x033C, 0x207), (0x039C, 0x405), (0x03A0, 0x900),
        (0x0394, 0), (0x0398, bits(16777215.0)),
    ]
    constants = [[0.0] * 4 for _ in range(192)]
    constants[91] = [0.0, 1.0, 1.0, 1.0]
    body = chunk(REGISTERS, b"".join(struct.pack("<II", *pair) for pair in state))
    body += program()
    body += chunk(CONSTANTS, b"".join(struct.pack("<4f", *row) for row in constants))
    body += chunk(LOAD, struct.pack("<II", 24, 92 * 4))
    if draws is not None:
        body += words((0x1D90, 0xFF000000), (0x1D94, 0xF0)) + draws
        body += words((0x012C, 0), (0x0130, 0)) + chunk(END)
        path.write_bytes(struct.pack("<7I", 0x4156324E, 1, MEMORY, 1, 7, 4, 0) + body)
        return path
    for frame in range(frames):
        body += words((0x1D90, 0xFF200000 + frame * 0x40), (0x1D94, 0xF0))
        body += rectangle(0, 0, 16, 16, 0xFFFF0000)
        body += rectangle(16, 0, 32, 16, 0xFF00FF00)
        body += words((0x0288, 8))
        for index, color in enumerate((0xFF1122AA, 0xFF77CC33)):
            body += write(TEXTURE, struct.pack("<I", color) * 64)
            body += rectangle(32 + 16 * index, 0, 48 + 16 * index, 16, 0)
        body += words((0x0288, 4), (0x1E94, 2), (0x1EA4, 90), (0x0B80, bits(8.0)),
                      (0x0B84, 0), (0x0B88, 0), (0x0B8C, 0))
        body += rectangle(0, 20, 16, 36, 0)
        body += words((0x1E94, 0), (0x012C, 0), (0x0130, 0))
    body += chunk(END)
    data = struct.pack("<7I", 0x4156324E, 1, MEMORY, frames, 7, 5 * frames, 0) + body
    path.write_bytes(data[:len(data) - cut])
    return path


def replay(tmp_path, source, name, renderer, scale="1", *options, device=None, warp=True,
           extra=()):
    env = frame_replay.environment(renderer, scale, device)
    env.update(extra)
    if warp:
        env["RECOMP_D3D11_WARP"] = "1"
    if renderer == "vulkan":
        env["RECOMP_VULKAN_VALIDATION"] = "1"
    return frame_replay.replay(source, tmp_path / name, env, *options, exe=EXE, timeout=120)


def picture(path):
    with Image.open(path) as opened:
        return opened.convert("RGB")


EXPECTED = {(8, 8): (255, 0, 0), (24, 8): (0, 255, 0), (40, 8): (0x11, 0x22, 0xAA),
            (56, 8): (0x77, 0xCC, 0x33), (12, 28): (0, 255, 255), (4, 28): (0x20, 0, 0),
            (40, 40): (0x20, 0, 0)}


def check_picture(path, frame=0, scale=1.0):
    shown = picture(path)
    assert shown.size == (round(WIDTH * scale), round(HEIGHT * scale))
    for (x, y), color in EXPECTED.items():
        if color == (0x20, 0, 0):
            color = (0x20, 0, 0x40 * frame)
        assert shown.getpixel((int(x * scale), int(y * scale))) == color, (x, y)


RENDERERS = ["cpu", "d3d11"] + [f"vulkan{number}" for number in VULKAN.split()]


@needs_exe
@pytest.mark.parametrize("renderer", RENDERERS)
def test_a_recording_gives_the_same_frames_every_time(tmp_path, renderer):
    source = recording(tmp_path / "frame.nv2a")
    device = renderer[6:] or None if renderer.startswith("vulkan") else None
    text = replay(tmp_path, source, "out", renderer.rstrip("0123456789") if device else renderer,
                  "1", "--passes", 2, device=device)
    assert "recording: 2 frame(s) from flip 7, 10 draws, 0 offsets outside" in text
    assert text.count(f"6 draws and clears, {WIDTH}x{HEIGHT}") == 4
    for frame in range(2):
        check_picture(tmp_path / f"out-{frame}.bmp", frame)
        assert (tmp_path / f"out-{frame}-pass1.bmp").read_bytes() == (
            tmp_path / f"out-{frame}.bmp").read_bytes()
        assert not (tmp_path / f"out-{frame}-full.bmp").exists()


@needs_exe
@pytest.mark.parametrize("renderer", RENDERERS[1:])
def test_a_scaled_replay_also_gives_the_full_picture(tmp_path, renderer):
    source = recording(tmp_path / "frame.nv2a", frames=1)
    device = renderer[6:] if renderer.startswith("vulkan") else None
    replay(tmp_path, source, "out", "vulkan" if device else renderer, "2.25", device=device)
    check_picture(tmp_path / "out-0.bmp")
    check_picture(tmp_path / "out-0-full.bmp", scale=2.25)


@needs_exe
@pytest.mark.parametrize("renderer", RENDERERS)
def test_a_pixel_is_followed_from_draw_to_draw(tmp_path, renderer):
    source = recording(tmp_path / "frame.nv2a", frames=1)
    device = renderer[6:] if renderer.startswith("vulkan") else None
    name = "vulkan" if device else renderer
    text = replay(tmp_path, source, "out", name, "1", "--trace", "24,8", "--trace", "12,28",
                  device=device)
    assert [line for line in text.splitlines() if line.startswith("trace")] == [
        "trace 24,8 draw 1 200000", "trace 12,28 draw 1 200000",
        "trace 24,8 draw 3 00FF00", "trace 12,28 draw 6 00FFFF"]
    replay(tmp_path, source, "part", name, "1", "--draw", 3, device=device)
    part = picture(tmp_path / "part-draw.bmp")
    assert part.getpixel((24, 8)) == (0, 255, 0)
    assert part.getpixel((40, 8)) == (0x20, 0, 0)
    assert not (tmp_path / "part-0.bmp").exists()


@needs_exe
@pytest.mark.parametrize("renderer", RENDERERS[1:])
@pytest.mark.parametrize("x_border,source_is_color,border", [
    (4, True, 0x00000000), (4, True, 0xFFFFFFFF), (3, True, 0xFF000000), (4, False, 0xFFFFFFFF),
])
def test_edges_and_borders_match_the_cpu_renderer(tmp_path, renderer, x_border,
                                                  source_is_color, border):
    source = recording(tmp_path / "frame.nv2a",
                       draws=edge_cases(x_border, source_is_color, border))
    device = renderer[6:] if renderer.startswith("vulkan") else None
    filtered = {"RECOMP_TEX_BILINEAR": "1"}
    replay(tmp_path, source, "cpu", "cpu", extra=filtered)
    replay(tmp_path, source, "gpu", "vulkan" if device else renderer, device=device,
           warp=False, extra=filtered)
    cpu, gpu = picture(tmp_path / "cpu-0.bmp"), picture(tmp_path / "gpu-0.bmp")
    for shown in cpu, gpu:
        # Both triangles of a box are drawn, and their common edge only once.
        assert {shown.getpixel((x, y)) for x in range(16) for y in range(16)} == {
            (0x10, 0x30, 0x10)}
        inside = {(x, y) for x in range(17, 33) for y in range(17)
                  if shown.getpixel((x, y)) != (0, 0, 0)}
        assert inside == {(x, y) for x in range(18, 30) for y in range(2, 13)}
        assert shown.getpixel((19, 7)) == (0x30, 0x10, 0x10)
        assert {shown.getpixel((x, y)) for x in range(20, 30) for y in range(2, 13)} == {
            (0x40, 0x20, 0x40)}
        assert shown.getpixel((12, 32)) == (0x20, 0x60, 0xC0)
        outside = (border >> 16 & 255, border >> 8 & 255, border & 255)
        assert shown.getpixel((12, 21)) == (outside if source_is_color else (0x20, 0x60, 0xC0))
        assert shown.getpixel((1, 32)) == (
            outside if source_is_color and x_border == 4 else (0x20, 0x60, 0xC0))
    assert frame_replay.measure(cpu, gpu)["max"] <= 3


@needs_exe
def test_a_movies_frame_is_the_titles_own_pixels(tmp_path):
    pixels = b"".join(struct.pack("<I", 0xFF000000 | x << 18 | y << 10 | 0x55)
                      for y in range(HEIGHT) for x in range(WIDTH))
    source = recording(tmp_path / "frame.nv2a", draws=write(COLOR, pixels))
    variants = frame_replay.make_variants(["1", "2.25"], VULKAN.split())
    (tmp_path / "out" / "frame").mkdir(parents=True)
    (tmp_path / "out" / "frame" / "d3d11-x2.25-0-full.bmp").write_bytes(b"from an earlier run")
    results = frame_replay.compare_recording(source, tmp_path / "out", variants, exe=EXE)
    assert "d3d11-x1 against cpu, frame 0" in results
    for key, found in results.items():
        assert found["max"] <= ("x2.25" in key), (key, found)     # it is read back resampled
    assert picture(tmp_path / "out" / "frame" / "cpu-0.bmp").getpixel((3, 5)) == (12, 20, 0x55)
    assert not list((tmp_path / "out").rglob("*-full.bmp"))


@needs_exe
def test_a_cut_recording_is_refused(tmp_path):
    source = recording(tmp_path / "frame.nv2a", cut=30)
    with pytest.raises(RuntimeError, match="is damaged"):
        replay(tmp_path, source, "out", "cpu")


@needs_exe
def test_the_tool_compares_every_renderer(tmp_path, capsys, monkeypatch):
    monkeypatch.setattr(frame_replay, "EXE", Path(EXE))
    recording(tmp_path / "frame.nv2a")
    devices = VULKAN.split()[:1]
    variants = [v for v in frame_replay.make_variants(["1", "2.25"], devices)]
    results = frame_replay.compare_recording(tmp_path / "frame.nv2a", tmp_path / "out", variants,
                                             passes=2)
    assert "d3d11-x1 against cpu, frame 1" in results
    if devices:
        assert f"vulkan{devices[0]}-x2.25 against d3d11-x2.25, frame 0" in results
    for key, found in results.items():
        assert found["max"] <= 1, (key, found)
    assert (tmp_path / "out" / "frame" / "sheet-x1-0.png").is_file()


def test_differences_are_counted_and_located():
    reference = Image.new("RGB", (40, 20), (10, 20, 30))
    candidate = reference.copy()
    candidate.putpixel((0, 0), (12, 20, 30))
    candidate.putpixel((33, 17), (10, 29, 30))
    candidate.putpixel((34, 17), (10, 20, 130))
    found = frame_replay.measure(reference, candidate)
    assert (found["max"], found["over_2"], found["over_8"], found["over_32"]) == (100, 2, 2, 1)
    assert found["where"] == [[32, 16]]
    assert found["percent_over_8"] == 0.25
    assert frame_replay.measure(reference, reference)["max"] == 0
    with pytest.raises(ValueError, match="sizes differ"):
        frame_replay.measure(reference, candidate.crop((0, 0, 4, 4)))


def test_a_replay_has_the_launchers_settings_and_no_others():
    base = {"PATH": "p", "RECOMP_GPU_ANISO": "1", "BRUTEFORCE_PROFILE": "1"}
    env = frame_replay.environment("vulkan", "4.5", 1, {"texture_filtering": "0"}, base)
    assert env["RECOMP_GPU"] == "vulkan" and env["RECOMP_GPU_SCALE"] == "4.5"
    assert env["RECOMP_GPU_MIPS"] == "0" and env["RECOMP_GPU_ANISO"] == "0"
    assert env["RECOMP_VULKAN_DEVICE"] == "1" and env["RECOMP_VULKAN_PRESENT"] == "0"
    assert "BRUTEFORCE_PROFILE" not in env and env["PATH"] == "p"
    names = [v[0] for v in frame_replay.make_variants(["1", "4.5"], [0, 1])]
    assert names == ["cpu", "d3d11-x1", "vulkan0-x1", "vulkan1-x1", "d3d11-x4.5",
                     "vulkan0-x4.5", "vulkan1-x4.5"]
