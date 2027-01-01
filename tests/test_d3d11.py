import csv
from concurrent.futures import ThreadPoolExecutor
from math import floor
import os
from pathlib import Path
import re
import statistics
import subprocess

import pytest


ROOT = Path(__file__).resolve().parents[1]
D3D11_EXE = os.environ.get("BRUTEFORCE_TEST_D3D11")
HARDWARE = os.environ.get("BRUTEFORCE_TEST_D3D11_HARDWARE") == "1"
pytestmark = pytest.mark.skipif(
    not D3D11_EXE, reason="set BRUTEFORCE_TEST_D3D11 to the native D3D11 parity fixture"
)
XBE = Path(os.environ.get(
    "BRUTEFORCE_TEST_XBE", ROOT / ".deps" / "xboxrecomp" / "tools" / "conformance" / "test.xbe"))
SIZE = 64


def render(mode, output):
    env = os.environ.copy()
    for key in [k for k in env if k.startswith("RECOMP_")]:
        del env[key]
    result = subprocess.run([D3D11_EXE, str(XBE), mode, str(output)], capture_output=True,
                            text=True, check=False, timeout=120, env=env)
    assert result.returncode == 0, result.stderr
    if mode == "gpu-vsh":
        checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
        assert checks and int(checks[-1][0]) >= 3, "every GPU program batch is verified"
        assert all(int(differ) == 0 for _, differ in checks), result.stderr
    data = output.read_bytes()
    assert len(data) == SIZE * SIZE * 4
    zpass = re.findall(r"^zpass (\d+)$", result.stdout, re.MULTILINE)
    assert zpass == ["1296"], "visibility test counts the 36x36 quad's pixels"
    assert "visibility 16 32 16 16 0 1120" in result.stdout
    return data


@pytest.mark.parametrize(("cpu_mode", "gpu_mode"), [
    ("cpu", "gpu"),                  # fixed function, transformed on the CPU
    ("cpu-vsh", "gpu-cpuvsh"),       # vertex program on the CPU, drawn on the GPU
    ("cpu-vsh", "gpu-vsh"),          # vertex program on the GPU (draw_vsh)
    ("cpu", "gpu-software-texture"),
    ("cpu", "gpu-async"),
    ("cpu", "gpu-direct-warp"),
    pytest.param("cpu", "gpu-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("cpu", "gpu-direct-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("cpu", "gpu-async-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_gpu_matches_cpu_reference(tmp_path, cpu_mode, gpu_mode):
    cpu = render(cpu_mode, tmp_path / "cpu.raw")
    gpu = render(gpu_mode, tmp_path / "gpu.raw")
    diffs = []
    for i in range(SIZE * SIZE):
        d = max(abs(a - b) for a, b in zip(cpu[4 * i:4 * i + 3], gpu[4 * i:4 * i + 3]))
        if d > 2:
            diffs.append((i % SIZE, i // SIZE))
    # The textured, blended, depth-tested, render-to-texture and rewritten-texture
    # regions, and the two diagonal edges that run through pixel centres.
    assert not diffs


@pytest.mark.parametrize("mode", ["gpu", "gpu-scale2-warp", "gpu-scale2-async"])
def test_gpu_scene_has_expected_content(tmp_path, mode):
    gpu = render(mode, tmp_path / "gpu.raw")

    def pixel(x, y):
        b, g, r, _ = gpu[4 * (y * SIZE + x):4 * (y * SIZE + x) + 4]
        return r, g, b

    assert pixel(1, 1) == (0x10, 0x20, 0x40), "cleared background"
    r, g, b = pixel(4, 60)
    assert r > 200 and g < 40, "render target's red, sampled without readback"
    assert pixel(46, 4) in ((255, 255, 255), (0, 0, 0)), "rewritten texture is black and white"
    assert pixel(46, 24) == (255, 0, 0), "original palette entry"
    assert pixel(56, 24) == (0, 255, 0), "palette rewrite in the same frame"


def render_compatibility_fixture(mode, output, **options):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env.update(options)
    return subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(output)],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )


def fixture_pixel(data, x, y):
    b, g, r, a = data[4 * (y * SIZE + x):4 * (y * SIZE + x) + 4]
    return r, g, b, a


def test_detailed_performance_counters(tmp_path):
    output = tmp_path / "perf-counters.raw"
    result = render_compatibility_fixture("gpu-perf-counters", output)
    assert result.returncode == 0, result.stderr
    assert len(output.read_bytes()) == SIZE * SIZE * 4
    assert "D3D11 performance counters validated" in result.stdout
    assert "diagnostic timing adds overhead" in result.stderr
    assert re.search(
        r'\[GPU-D3D11\] device adapter=".+?" .* '
        r'driver=\S+ feature_level=0x[0-9A-F]+',
        result.stderr,
    )


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("strict", ["0", "1"])
@pytest.mark.parametrize("in_place", ["", "0"])
def test_texture_allocation_lifetimes_and_checked_reads(
        tmp_path, device, decoder, strict, in_place):
    result = render_compatibility_fixture(
        f"gpu-texture-lifetime-{decoder}-{device}", tmp_path / "unused.raw",
        RECOMP_GPU_TEXTURE_BOUNDS=strict, RECOMP_GPU_COMPARE_IN_PLACE=in_place,
    )
    assert result.returncode == 0, result.stderr
    assert "texture lifetime, bounds and checked reads verified" in result.stdout


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("scale", ["", "-scale2"])
@pytest.mark.parametrize("strict", ["0", "1"])
def test_color_alias_validity_and_bound_target_snapshot(tmp_path, device, scale, strict):
    result = render_compatibility_fixture(
        f"gpu-color-alias{scale}-{device}", tmp_path / "unused.raw",
        RECOMP_GPU_TEXTURE_BOUNDS=strict)
    assert result.returncode == 0, result.stderr
    assert "color surface alias validity verified" in result.stdout
    assert "color surface region aliases verified" in result.stdout


def test_compare_in_place_option_rejects_invalid_values(tmp_path):
    result = render_compatibility_fixture(
        "gpu-texture-lifetime-warp", tmp_path / "unused.raw",
        RECOMP_GPU_COMPARE_IN_PLACE="invalid")
    assert result.returncode != 0
    assert "RECOMP_GPU_COMPARE_IN_PLACE must be 0 or 1" in result.stderr


def test_texture_bounds_option_rejects_invalid_values(tmp_path):
    result = render_compatibility_fixture(
        "gpu-texture-lifetime-warp", tmp_path / "unused.raw",
        RECOMP_GPU_TEXTURE_BOUNDS="invalid")
    assert result.returncode != 0
    assert "RECOMP_GPU_TEXTURE_BOUNDS must be 0 or 1" in result.stderr


@pytest.mark.parametrize("event_failure", [False, True])
def test_shader_preparation_diagnostics_are_bounded(tmp_path, event_failure):
    mode = "gpu-vsh-shader-diag-event" if event_failure else "gpu-vsh"
    result = render_compatibility_fixture(
        mode, tmp_path / "shader.raw", RECOMP_GPU_SHADER_DIAG="1")
    assert result.returncode == 0, result.stderr
    lines = [line for line in result.stderr.splitlines() if "[GPU-SHADER]" in line]
    assert 0 < len(lines) <= 32
    assert any("queued key=" in line for line in lines)
    assert any("compile-start key=" in line for line in lines)
    assert any("prepare-ready key=" in line for line in lines)
    if event_failure:
        assert any("worker event creation failed" in line for line in lines)


def test_shader_diagnostics_are_off_by_default_and_validate_option(tmp_path):
    result = render_compatibility_fixture("gpu-vsh", tmp_path / "shader.raw")
    assert result.returncode == 0, result.stderr
    assert "[GPU-SHADER]" not in result.stderr
    invalid = render_compatibility_fixture(
        "gpu-vsh", tmp_path / "bad.raw", RECOMP_GPU_SHADER_DIAG="bad")
    assert invalid.returncode != 0
    assert "RECOMP_GPU_SHADER_DIAG must be 0 or 1" in invalid.stderr


def assert_vsh_verification(result, expected_fetch=None):
    reports = re.findall(
        r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ; "
        r"(\d+) vertices, (\d+) differ, (\d+) skipped \(odd inputs\)",
        result.stderr,
    )
    assert reports, result.stderr
    for batches, bad_batches, vertices, bad_vertices, skipped in reports:
        assert int(batches) > 0 and int(vertices) > 0
        assert int(bad_batches) == int(bad_vertices) == int(skipped) == 0, result.stderr
    assert "differs in" not in result.stderr
    if expected_fetch:
        counts = re.search(
            r"programs on the GPU: (\d+) raw, (\d+) gathered; (\d+) declined",
            result.stderr,
        )
        assert counts, result.stderr
        raw, gathered, declined = map(int, counts.groups())
        assert declined == 0
        assert (raw > 0 and gathered == 0) if expected_fetch == "raw" else (gathered > 0 and raw == 0)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("short_size", [3, 4])
@pytest.mark.parametrize("ubyte_size", [3, 4])
@pytest.mark.parametrize("fetch", ["raw", "gathered"])
def test_gpu_vertex_packed_formats_match_interpreter(
    tmp_path, device, short_size, ubyte_size, fetch
):
    suffix = f"vsh-packed-short{short_size}-ubyte{ubyte_size}"
    images = []
    for mode in (f"cpu-{suffix}", f"gpu-{suffix}-{device}"):
        output = tmp_path / f"{mode}.raw"
        result = render_compatibility_fixture(
            mode, output, RECOMP_GPU_VSH_RAW="0" if fetch == "gathered" else "1"
        )
        assert result.returncode == 0, result.stderr
        if mode.startswith("gpu"):
            assert_vsh_verification(result, fetch)
        images.append(output.read_bytes())
    for image in images:
        assert len(image) == SIZE * SIZE * 4
        assert fixture_pixel(image, 4, 8) == (32, 128, 224, 255)
        assert fixture_pixel(image, 40, 40) == (0, 0, 0, 255)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("fetch", ["raw", "gathered"])
def test_gpu_vertex_relative_constants_match_interpreter(tmp_path, device, fetch):
    expected = [
        (255, 0, 255, 255), (255, 0, 0, 255), (0, 255, 0, 255),
        (0, 0, 255, 255), (255, 255, 0, 255), (0, 255, 255, 255),
        (255, 255, 255, 255), (255, 255, 255, 255),
    ]
    for mode in ("cpu-vsh-relative", f"gpu-vsh-relative-{device}"):
        output = tmp_path / f"{mode}.raw"
        result = render_compatibility_fixture(
            mode, output, RECOMP_GPU_VSH_RAW="0" if fetch == "gathered" else "1"
        )
        assert result.returncode == 0, result.stderr
        if mode.startswith("gpu"):
            assert_vsh_verification(result, fetch)
        image = output.read_bytes()
        assert len(image) == SIZE * SIZE * 4
        for i, color in enumerate(expected):
            assert fixture_pixel(image, 7 + (i % 4) * 16, 7 + (i // 4) * 20) == color


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("enabled", [False, True])
def test_gpu_vertex_culling_matches_cpu_and_strip_winding(tmp_path, device, enabled):
    expected = [(1, 1), (1, 0), (0, 1), (0, 1), (0, 0), (1, 1), (1, 0)]
    if not enabled:
        expected = [(1, 1)] * len(expected)
    switch = "on" if enabled else "off"
    modes = [
        f"cpu-vsh-cull-{switch}", f"gpu-cpuvsh-cull-{switch}-{device}",
        f"gpu-vsh-cull-{switch}-{device}",
    ]
    for mode in modes:
        output = tmp_path / f"{mode}.raw"
        result = render_compatibility_fixture(mode, output)
        assert result.returncode == 0, result.stderr
        if mode.startswith("gpu-vsh"):
            assert_vsh_verification(result, "raw")
            skipped = result.stderr.count("[VSH-VERIFY] skipped fully culled batch:")
            assert skipped == (3 if enabled else 0), result.stderr
        images = output.read_bytes()
        frame_bytes = SIZE * SIZE * 4
        assert len(images) == frame_bytes * len(expected)
        for i, (clockwise, counter) in enumerate(expected):
            frame = images[i * frame_bytes:(i + 1) * frame_bytes]
            assert fixture_pixel(frame, 8, 8) == ((255, 0, 0, 255) if clockwise else (0, 0, 0, 255))
            assert fixture_pixel(frame, 40, 8) == ((0, 255, 0, 255) if counter else (0, 0, 0, 255))
            strip = (0, 0, 255, 255) if clockwise else (0, 0, 0, 255)
            assert fixture_pixel(frame, 8, 40) == strip
            assert fixture_pixel(frame, 20, 52) == strip


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
def test_texture_cache_observes_same_frame_and_unsampled_rewrites(tmp_path, device, decoder):
    images = []
    for mode in ("cpu-cache-rewrite", f"gpu-cache-rewrite-{decoder}-{device}"):
        output = tmp_path / f"{mode}.raw"
        result = render_compatibility_fixture(mode, output)
        assert result.returncode == 0, result.stderr
        images.append(output.read_bytes())
    for image in images:
        assert fixture_pixel(image, 5, 5) == (255, 0, 0, 255)
        assert fixture_pixel(image, 19, 5) == (0, 255, 0, 255)
        assert fixture_pixel(image, 5, 21) == (0, 255, 0, 255)
        assert fixture_pixel(image, 19, 21) == (0, 0, 255, 255)


def test_texture_descriptor_index_handles_lifecycle_and_collisions(tmp_path):
    result = render_compatibility_fixture(
        "gpu-texture-index", tmp_path / "unused.raw"
    )
    assert result.returncode == 0, result.stderr
    assert "texture descriptor index passed" in result.stdout


def test_texture_descriptor_linear_reference_preserves_exact_cache_behavior(tmp_path):
    images = []
    for option in ("0", "1"):
        output = tmp_path / f"texture-index-{option}.raw"
        result = render_compatibility_fixture(
            "gpu-cache-rewrite-compute-warp", output, RECOMP_GPU_TEX_INDEX=option
        )
        assert result.returncode == 0, result.stderr
        if option == "0":
            assert "using diagnostic linear reference lookup" in result.stderr
        else:
            assert "using diagnostic linear reference lookup" not in result.stderr
        images.append(output.read_bytes())
    assert images[0] == images[1]


def test_comparing_in_place_draws_what_copying_first_draws(tmp_path):
    images = []
    for option in ("0", "1"):
        output = tmp_path / f"in-place-{option}.raw"
        result = render_compatibility_fixture(
            "gpu-cache-rewrite-compute-warp", output, RECOMP_GPU_COMPARE_IN_PLACE=option
        )
        assert result.returncode == 0, result.stderr
        images.append(output.read_bytes())
    assert images[0] == images[1]


def test_invalid_texture_descriptor_index_option_is_rejected(tmp_path):
    result = render_compatibility_fixture(
        "gpu-cache-rewrite-compute-warp", tmp_path / "unused.raw",
        RECOMP_GPU_TEX_INDEX="invalid",
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_TEX_INDEX must be 0 or 1" in result.stderr


def test_approximate_cache_is_opt_in_and_warns_about_stale_textures(tmp_path):
    output = tmp_path / "approximate-cache.raw"
    result = render_compatibility_fixture(
        "gpu-cache-rewrite", output, RECOMP_GPU_TEX_CACHE_APPROX="1"
    )
    assert result.returncode == 0, result.stderr
    assert "experimental approximate texture cache enabled" in result.stderr
    image = output.read_bytes()
    assert fixture_pixel(image, 19, 5) == (255, 0, 0, 255)
    assert fixture_pixel(image, 19, 21) == (0, 255, 0, 255)


def test_invalid_approximate_cache_option_is_rejected(tmp_path):
    result = render_compatibility_fixture(
        "gpu-cache-rewrite", tmp_path / "unused.raw", RECOMP_GPU_TEX_CACHE_APPROX="invalid"
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_TEX_CACHE_APPROX must be 0 or 1" in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("approximate", ["0", "1"])
def test_unsupported_texture_cache_preserves_other_texture_paths(
        tmp_path, device, decoder, approximate):
    output = tmp_path / "unsupported-cache.raw"
    result = render_compatibility_fixture(
        f"gpu-unsupported-cache-{decoder}-{device}", output,
        RECOMP_GPU_TEX_CACHE_APPROX=approximate,
    )
    assert result.returncode == 0, result.stderr
    assert result.stderr.count("cannot decode texture format 0x2E") == 1
    image = output.read_bytes()
    assert fixture_pixel(image, 5, 5) == fixture_pixel(image, 19, 5)
    assert fixture_pixel(image, 35, 5) == (0, 255, 0, 255)
    assert fixture_pixel(image, 49, 5) == (0, 0, 255, 255)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("approximate", ["0", "1"])
def test_failed_texture_uploads_remain_retryable_without_using_cache_slots(
        tmp_path, device, approximate):
    output = tmp_path / "failed-upload-cache.raw"
    result = render_compatibility_fixture(
        f"gpu-failed-upload-cache-{device}", output,
        RECOMP_GPU_TEX_CACHE_APPROX=approximate, RECOMP_GPU_TEXLOG="1",
    )
    assert result.returncode == 0, result.stderr
    assert result.stderr.count("texture upload failed") == 4
    assert result.stderr.count("discarded failed upload (1 cache entries)") == 4
    image = output.read_bytes()
    assert fixture_pixel(image, 5, 5) == (0, 255, 0, 255)
    assert fixture_pixel(image, 19, 5) == (0, 255, 0, 255)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("stage", [0, 1])
def test_short_p8_palettes_end_at_guard_page(tmp_path, device, decoder, stage):
    suffix = f"-stage{stage}" if stage else ""
    images = []
    for mode in (f"cpu-p8{suffix}", f"gpu-p8{suffix}-{decoder}-{device}"):
        output = tmp_path / f"{mode}.raw"
        result = render_compatibility_fixture(mode, output)
        assert result.returncode == 0, result.stderr
        images.append(output.read_bytes())
    expected = [(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255),
                (255, 255, 0, 255)]
    for image in images:
        assert [fixture_pixel(image, 5 + i * 14, 5) for i in range(4)] == expected


@pytest.mark.parametrize("mode,diagnostic", [
    ("gpu-p8-invalid-index", "P8 index 32 exceeds 32-entry palette"),
    ("gpu-p8-stage1-invalid-index", "P8 index 32 exceeds 32-entry palette"),
    ("gpu-p8-short-allocation", "P8 palette allocation is too short"),
    ("gpu-p8-rewrite-invalid-index", "P8 index 32 exceeds 32-entry palette"),
    ("gpu-p8-rewrite-stage1-invalid-index", "P8 index 32 exceeds 32-entry palette"),
    ("gpu-p8-rewrite-shrink", "P8 index 32 exceeds 32-entry palette"),
    ("gpu-p8-rewrite-stage1-shrink", "P8 index 32 exceeds 32-entry palette"),
    ("gpu-p8-bad-range-unreadable-palette", "P8 palette span at"),
    ("gpu-p8-bad-range-unreadable-texture", "P8 texture span at"),
    ("gpu-p8-bad-range-short-texture", "P8 texture allocation is too short"),
])
def test_invalid_p8_palette_is_reported_before_read(tmp_path, mode, diagnostic):
    result = render_compatibility_fixture(mode, tmp_path / "unused.raw")
    assert result.returncode != 0
    assert diagnostic in result.stderr
    if "unreadable" in mode:
        assert "is not readable" in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("stage", [0, 1])
@pytest.mark.parametrize("approximate", ["0", "1"])
@pytest.mark.parametrize("protected", ["texture", "palette"])
def test_cached_p8_ranges_are_rechecked_after_protection_changes(
        tmp_path, device, decoder, stage, approximate, protected):
    result = render_compatibility_fixture(
        f"gpu-p8-reprotect-{protected}-stage{stage}-{decoder}-{device}",
        tmp_path / "unused.raw", RECOMP_GPU_TEX_CACHE_APPROX=approximate,
    )
    assert result.returncode != 0
    assert f"P8 {protected} span at" in result.stderr
    assert "is not readable" in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("stage", [0, 1])
def test_short_p8_indices_and_palette_rewrite_in_same_frame(tmp_path, device, decoder, stage):
    suffix = f"-stage{stage}" if stage else ""
    for mode in (f"cpu-p8-rewrite{suffix}", f"gpu-p8-rewrite{suffix}-{decoder}-{device}"):
        output = tmp_path / f"{mode}.raw"
        result = render_compatibility_fixture(mode, output)
        assert result.returncode == 0, result.stderr
        image = output.read_bytes()
        assert [fixture_pixel(image, x, 5) for x in (5, 19, 33)] == [
            (255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255)
        ]


@pytest.mark.parametrize("mode", ["device-alive", "device-unrelated"])
def test_device_health_check_does_not_report_loss_for_unrelated_results(tmp_path, mode):
    output = tmp_path / "device-marker"
    result = render_compatibility_fixture(mode, output)
    assert result.returncode == 0, result.stderr
    assert output.read_bytes() == b"pending completed"
    assert "device lost" not in result.stderr


@pytest.mark.parametrize("mode", [
    "device-result-removed", "device-result-reset", "device-result-hung",
    "device-result-driver", "device-reason-hung", "device-reason-invalid", "device-pending",
])
def test_device_loss_fails_before_synthetic_work_is_completed(tmp_path, mode):
    output = tmp_path / "device-marker"
    result = render_compatibility_fixture(mode, output)
    assert result.returncode != 0
    assert "device lost during synthetic pending GPU work" in result.stderr
    assert "recovery is not implemented" in result.stderr
    assert output.read_bytes() == b"pending"


@pytest.mark.parametrize(("mode", "completed"), [
    ("device-poll-healthy", True),
    ("device-poll-pending", False),
])
def test_visibility_poll_preserves_completion_state(tmp_path, mode, completed):
    output = tmp_path / "device-marker"
    result = render_compatibility_fixture(mode, output)
    assert result.returncode == 0, result.stderr
    assert output.read_bytes() == (b"pending completed" if completed else b"pending")


@pytest.mark.parametrize("mode", ["device-poll-lost", "device-poll-result-removed"])
def test_visibility_poll_reports_loss_without_completing_work(tmp_path, mode):
    output = tmp_path / "device-marker"
    result = render_compatibility_fixture(mode, output)
    assert result.returncode != 0
    assert "device lost during synthetic visibility poll" in result.stderr
    assert output.read_bytes() == b"pending"


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("scale", ["", "-scale2"])
def test_pipeline_clean_readback_elision_preserves_every_guest_frame(tmp_path, device, scale):
    images = []
    for option in ("0", "1"):
        output = tmp_path / f"clean-{scale}-{device}-{option}.raw"
        result = render_compatibility_fixture(
            f"gpu-pipeline-clean{scale}-{device}", output, RECOMP_GPU_SKIP_CLEAN_READBACK=option,
        )
        assert result.returncode == 0, result.stderr
        expected = "copies 2 coherent 2" if option == "1" and not scale else "copies 4 coherent 0"
        assert expected in result.stdout
        images.append(output.read_bytes())
    assert images[0] == images[1]
    assert len(images[0]) == 4 * SIZE * SIZE * 4
    if not scale:
        assert fixture_pixel(images[0][:SIZE * SIZE * 4], 0, 0) == (0x11, 0x22, 0x33, 0xFF)
        assert fixture_pixel(images[0][SIZE * SIZE * 4:2 * SIZE * SIZE * 4], 0, 0) == (
            0xAB, 0xCD, 0xEF, 0xFF
        )


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("boundary", ["seed", "upload", "mirror", "wait", "readback"])
def test_pipeline_coherence_races_force_reference_readback(tmp_path, device, boundary):
    result = render_compatibility_fixture(
        f"gpu-pipeline-coherence-{boundary}-{device}", tmp_path / "unused.raw",
        RECOMP_GPU_SKIP_CLEAN_READBACK="1",
    )
    assert result.returncode == 0, result.stderr
    assert "guest coherence race safely fell back" in result.stdout


@pytest.mark.parametrize("debug", ["stats", "dump-gate"])
def test_pipeline_debug_consumers_force_full_readback(tmp_path, debug):
    output = tmp_path / "debug.raw"
    options = {"RECOMP_GPU_SKIP_CLEAN_READBACK": "1"}
    if debug == "stats":
        options["RECOMP_FRAME_STATS"] = str(tmp_path / "frames.csv")
    else:
        options["RECOMP_FB_DUMP_FLIPS"] = str(tmp_path / "not-present")
    result = render_compatibility_fixture("gpu-pipeline-clean-warp", output, **options)
    assert result.returncode == 0, result.stderr
    assert "copies 4 coherent 0" in result.stdout
    if debug == "stats":
        rows = (tmp_path / "frames.csv").read_text().splitlines()
        assert len(rows) == 5
        assert all(row.split(",")[4] != "0000000000000000" for row in rows[1:])


def test_pipeline_statistics_hashes_and_flip_dumps_match_reference(tmp_path):
    results = []
    for option in ("0", "1"):
        output = tmp_path / f"frames-{option}.raw"
        stats = tmp_path / f"statistics-{option}.csv"
        prefix = str(tmp_path / f"dump-{option}-")
        result = render_compatibility_fixture(
            "gpu-pipeline-clean-warp", output, RECOMP_GPU_SKIP_CLEAN_READBACK=option,
            RECOMP_FRAME_STATS=str(stats), RECOMP_FB_DUMP=prefix,
            RECOMP_FB_DUMP_FLIPS="1", RECOMP_FB_DUMP_FLIP_ID="1",
        )
        assert result.returncode == 0, result.stderr
        assert "copies 4 coherent 0" in result.stdout
        with stats.open(newline="", encoding="ascii") as stream:
            rows = [(row["flip"], row["hash"], row["distinct"]) for row in csv.DictReader(stream)]
        dumps = [path.read_bytes() for path in sorted(tmp_path.glob(f"dump-{option}-*.bmp"))]
        assert len(rows) == len(dumps) == 4
        results.append((output.read_bytes(), rows, dumps))
    assert results[0] == results[1]


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_pipeline_16bit_readback_is_not_elided(tmp_path, device):
    result = render_compatibility_fixture(
        f"gpu-pipeline-16bit-{device}", tmp_path / "unused.raw",
        RECOMP_GPU_SKIP_CLEAN_READBACK="1",
    )
    assert result.returncode == 0, result.stderr
    assert "16-bit readback retained" in result.stdout


def test_pipeline_clean_readback_option_rejects_invalid_values(tmp_path):
    result = render_compatibility_fixture(
        "gpu-pipeline-clean-warp", tmp_path / "unused.raw", RECOMP_GPU_SKIP_CLEAN_READBACK="yes",
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_SKIP_CLEAN_READBACK must be 0 or 1" in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_pipeline_backpressures_work_even_without_flips(tmp_path, device):
    marker = tmp_path / "queue-marker"
    result = render_compatibility_fixture(f"gpu-pipeline-queue-{device}", marker)
    assert result.returncode == 0, result.stderr
    assert "bounded GPU queue verified" in result.stdout
    assert marker.read_bytes() == b"pending completed"


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_device_is_checked_per_report_and_batch(tmp_path, device):
    marker = tmp_path / "check-marker"
    result = render_compatibility_fixture(f"gpu-pipeline-device-checks-async-{device}", marker)
    assert result.returncode == 0, result.stderr
    assert "device checks" in result.stdout
    assert marker.read_bytes() == b"pending completed"


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("mode", ["lost-report", "lost-report-ready"])
def test_lost_device_writes_no_visibility_report(tmp_path, device, mode):
    marker = tmp_path / "check-marker"
    result = render_compatibility_fixture(
        f"gpu-pipeline-device-checks-async-{mode}-{device}", marker)
    assert result.returncode != 0
    assert "device lost during" in result.stderr
    assert marker.read_bytes() == b"pending untouched"


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_lost_device_stops_within_one_batch_of_work(tmp_path, device):
    marker = tmp_path / "check-marker"
    result = render_compatibility_fixture(
        f"gpu-pipeline-device-checks-async-lost-work-{device}", marker)
    assert result.returncode != 0
    assert "device lost during submitting GPU work" in result.stderr
    stopped = re.fullmatch(rb"pending after (\d+)", marker.read_bytes())
    assert stopped and int(stopped[1]) <= 128


@pytest.mark.parametrize(("mode", "diagnostic"), [
    ("queue-query", "CreateQuery(GPU work) failed"),
    ("queue-wait", "GetData(GPU work) failed"),
    ("queue-device", "device lost during waiting for GPU work"),
    ("readback-failure", "cannot make tracked color surface"),
    ("readback-failure-guard", "cannot make tracked color surface"),
    ("readback-failure-readonly", "cannot make tracked color surface"),
    ("readback-failure-race", "changed during readback"),
    ("readback-loss", "device lost during mapping surface readback"),
])
def test_pipeline_failure_never_completes_guest_visible_work(tmp_path, mode, diagnostic):
    marker = tmp_path / "failure-marker"
    result = render_compatibility_fixture(f"gpu-pipeline-{mode}-warp", marker)
    assert result.returncode != 0
    assert diagnostic in result.stderr
    assert marker.read_bytes() == b"pending"


@pytest.mark.parametrize("vertex", ["base", "extended", "vsh"])
@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize(("resource", "message"), [
    ("depth", "refusing to draw with untracked default depth writes"),
    ("blend", "refusing to draw with a default blend or color mask"),
    ("sampler", "refusing to draw with a missing sampler"),
])
def test_pipeline_draw_state_failure_does_not_draw(tmp_path, vertex, device, resource, message):
    marker = tmp_path / "draw-state-marker"
    result = render_compatibility_fixture(
        f"gpu-pipeline-{resource}-state-{vertex}-{device}", marker
    )
    assert result.returncode != 0
    assert message in result.stderr
    assert marker.read_bytes() == b"pending"


@pytest.mark.parametrize(("failure", "diagnostic"), [
    ("acquire", "producer shared frame acquire failed"),
    ("release", "producer shared frame release failed"),
    ("loss", "device lost during acquiring producer shared frame"),
])
@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_pipeline_shared_producer_ownership_failure_stops(tmp_path, failure, diagnostic, device):
    marker = tmp_path / "producer-marker"
    result = render_compatibility_fixture(
        f"gpu-pipeline-producer-direct-{failure}-{device}", marker
    )
    assert result.returncode != 0
    assert diagnostic in result.stderr
    assert marker.read_bytes() == b"pending"


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("vertex", ["", "-vsh"])
@pytest.mark.parametrize("mips", ["0", "1"])
def test_pipeline_packed_revision_and_overlap_guards(tmp_path, device, vertex, mips):
    result = render_compatibility_fixture(
        f"gpu-pipeline-stencil{vertex}-{device}", tmp_path / "unused.raw", RECOMP_GPU_MIPS=mips,
    )
    assert result.returncode == 0, result.stderr
    assert "packed revision and overlap guards verified" in result.stdout
    assert "depth texture alias rejected" in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_pipeline_scaled_depth_guest_range_covers_all_rows(tmp_path, device):
    result = render_compatibility_fixture(
        f"gpu-pipeline-scaled-z-overlap-scale05-{device}", tmp_path / "unused.raw"
    )
    assert result.returncode == 0, result.stderr
    assert "scaled depth guest-range overlap verified" in result.stdout


def render_with_shader_cache(tmp_path, device, cache, index, enabled="1", vertex_program=False):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env["RECOMP_GPU_PSCACHE"] = enabled
    env["RECOMP_GPU_PSCACHE_DIR"] = str(cache)
    output = tmp_path / f"shader-cache-{index}.raw"
    mode = "gpu-vsh" if vertex_program else "gpu"
    if device == "hardware":
        mode += "-hardware"
    result = subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(output)],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode == 0, result.stderr
    return output.read_bytes(), result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_persistent_pixel_shader_cache_preserves_frames_and_recovers_damage(tmp_path, device):
    cache = tmp_path / "shader-\u65e5"
    cache.mkdir()
    baseline, off_log = render_with_shader_cache(tmp_path, device, cache, "off", enabled="0")
    assert "[GPU-PSCACHE]" not in off_log
    assert not list(cache.iterdir())
    cold, cold_log = render_with_shader_cache(tmp_path, device, cache, "cold")
    entries = sorted(cache.glob("ps_*.bin"))
    assert entries and "[GPU-PSCACHE] compiled in " in cold_log
    warm, warm_log = render_with_shader_cache(tmp_path, device, cache, "warm")
    assert "[GPU-PSCACHE] hit in " in warm_log
    assert "[GPU-PSCACHE] compiled in " not in warm_log
    assert baseline == cold == warm

    for index, damage in enumerate(("truncated", "header", "key", "checksum")):
        original = entries[0].read_bytes()
        if damage == "truncated":
            changed = original[:10]
        else:
            changed = bytearray(original)
            offset = {"header": 0, "key": 8, "checksum": -1}[damage]
            changed[offset] ^= 0xFF
        entries[0].write_bytes(changed)
        recovered, recovery_log = render_with_shader_cache(tmp_path, device, cache, f"recovery-{index}")
        assert recovered == baseline
        assert "cache entry; recompiling" in recovery_log or "cache bytecode; recompiling" in recovery_log
        assert "[GPU-PSCACHE] compiled in " in recovery_log
        repaired, repaired_log = render_with_shader_cache(tmp_path, device, cache, f"repaired-{index}")
        assert repaired == baseline
        assert "[GPU-PSCACHE] hit in " in repaired_log
        assert "[GPU-PSCACHE] compiled in " not in repaired_log
    assert not list(cache.glob("*.tmp"))


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_shader_cache_preserves_gpu_vertex_program_frames(tmp_path, device):
    cache = tmp_path / "cache"
    cache.mkdir()
    baseline, _ = render_with_shader_cache(
        tmp_path, device, cache, "vertex-off", enabled="0", vertex_program=True
    )
    cold, cold_log = render_with_shader_cache(
        tmp_path, device, cache, "vertex-cold", vertex_program=True
    )
    warm, warm_log = render_with_shader_cache(
        tmp_path, device, cache, "vertex-warm", vertex_program=True
    )
    assert baseline == cold == warm
    assert "[GPU-PSCACHE] compiled in " in cold_log
    assert "[GPU-PSCACHE] hit in " in warm_log
    assert "[GPU-PSCACHE] compiled in " not in warm_log


def test_shader_cache_keys_cover_all_compiler_inputs(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env["RECOMP_GPU_PSCACHE"] = "1"
    env["RECOMP_GPU_PSCACHE_DIR"] = str(tmp_path)
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-cache-keys", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode == 0, result.stderr
    assert "shader cache keys passed" in result.stdout


@pytest.mark.parametrize("block", ["locked", "readonly"])
@pytest.mark.parametrize("entry", ["same", "different", "corrupt"])
def test_shader_cache_existing_entry_during_blocked_publication(tmp_path, block, entry):
    cache = tmp_path / "cache"
    cache.mkdir()
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env.update({"RECOMP_GPU_PSCACHE": "1", "RECOMP_GPU_PSCACHE_DIR": str(cache)})
    mode = f"gpu-cache-publish-{block}-{entry}"
    result = subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode == 0, result.stderr
    assert "shader cache publication fixture passed" in result.stdout
    assert list(cache.glob("ps_*.bin"))
    assert not list(cache.glob("*.tmp"))
    if entry != "same":
        assert "[GPU-PSCACHE] cannot publish cache entry" in result.stderr
        assert "identical entry already present" not in result.stderr
        if entry == "corrupt":
            assert "invalid or truncated cache entry" in result.stderr
    else:
        assert "[GPU-PSCACHE] cannot publish cache entry" not in result.stderr
        assert "identical entry already present" in result.stderr


@pytest.mark.parametrize("exhausted", [False, True])
def test_shader_cache_temporary_name_collisions(tmp_path, exhausted):
    cache = tmp_path / "cache"
    cache.mkdir()
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env.update({"RECOMP_GPU_PSCACHE": "1", "RECOMP_GPU_PSCACHE_DIR": str(cache)})
    mode = "gpu-cache-temp-exhausted" if exhausted else "gpu-cache-temp-retry"
    result = subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode == 0, result.stderr
    assert "shader cache temporary collision fixture passed" in result.stdout
    assert not list(cache.glob("*.tmp"))
    if exhausted:
        assert "[GPU-PSCACHE] cannot create cache entry" in result.stderr
    else:
        assert "[GPU-PSCACHE] cannot create cache entry" not in result.stderr
        assert "[GPU-PSCACHE] cannot publish cache entry" not in result.stderr


def test_shader_cache_default_directory_and_concurrent_writers(tmp_path):
    local = tmp_path / "local-\u65e5"
    local.mkdir()
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env.update({"RECOMP_GPU_PSCACHE": "1", "LOCALAPPDATA": str(local)})
    processes = []
    outputs = [tmp_path / "concurrent-1.raw", tmp_path / "concurrent-2.raw"]
    for output in outputs:
        processes.append(subprocess.Popen(
            [D3D11_EXE, str(XBE), "gpu", str(output)],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env,
        ))
    for process in processes:
        _, stderr = process.communicate(timeout=120)
        assert process.returncode == 0, stderr
        assert "cannot publish cache entry" not in stderr
    cache = local / "BruteForce" / "shader-cache"
    assert list(cache.glob("ps_*.bin"))
    assert not list(cache.glob("*.tmp"))
    assert outputs[0].read_bytes() == outputs[1].read_bytes()
    warm, log = render_with_shader_cache(tmp_path, "warp", cache, "concurrent-warm")
    assert warm == outputs[0].read_bytes()
    assert "[GPU-PSCACHE] hit in " in log
    assert "[GPU-PSCACHE] compiled in " not in log


def test_shader_cache_invalid_setting_and_unavailable_directory_are_reported(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    env["RECOMP_GPU_PSCACHE"] = "invalid"
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu", str(tmp_path / "invalid.raw")],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_PSCACHE must be 0 or 1" in result.stderr

    baseline, _ = render_with_shader_cache(tmp_path, "warp", tmp_path / "missing", "base", enabled="0")
    fallback, log = render_with_shader_cache(tmp_path, "warp", tmp_path / "missing", "fallback")
    assert fallback == baseline
    assert "RECOMP_GPU_PSCACHE_DIR must be an existing directory" in log
    assert "cache unavailable; shaders will compile normally" in log


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_gpu_texture_decode_matches_cpu(device, tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), f"textures-{device}", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode == 0, result.stderr
    assert "texture cases 140" in result.stdout
    assert "mip compute cases 40" in result.stdout
    assert "short P8 cube cases 4" in result.stdout


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decode", ["0", "1"])
@pytest.mark.parametrize(("mips", "aniso", "approximate"), [
    ("0", "0", "0"), ("0", "1", "0"),
    ("1", "0", "0"), ("1", "1", "0"), ("1", "1", "1"),
])
def test_mip_layout_uploads_cache_and_guards(tmp_path, device, decode, mips, aniso, approximate):
    result = render_compatibility_fixture(
        f"mipmaps-{device}", tmp_path / "unused.raw",
        RECOMP_GPU_MIPS=mips, RECOMP_GPU_ANISO=aniso,
        RECOMP_GPU_TEX_DECODE=decode, RECOMP_GPU_TEX_CACHE_APPROX=approximate,
    )
    assert result.returncode == 0, result.stderr
    for message in ("mip layout cases passed", "mip sampler cases passed",
                    "mip sampler cache cases passed", "mip uploads and cache cases passed",
                    "guarded mip fallback cases passed"):
        assert message in result.stdout
    if mips == "1":
        assert "guarded odd-width YUV cases passed" in result.stdout
        assert "falling back to level 0" in result.stderr
        for warning in ("unknown minification filter", "unknown magnification filter",
                        "convolution approximated by linear filtering",
                        "LOD bias clamped to the D3D11 limit",
                        "inverted LOD clamps collapsed to the maximum"):
            assert warning in result.stderr
    if mips == "0" and aniso == "1":
        assert "inactive without RECOMP_GPU_MIPS=1" in result.stderr
    if mips == "1" and approximate == "1":
        assert "mipped textures use exact snapshots" in result.stderr


def test_mipmaps_default_off_and_anisotropy_alone_preserve_output(tmp_path):
    images = []
    for label, options in (("default", {}), ("off", {"RECOMP_GPU_MIPS": "0"}),
                           ("aniso", {"RECOMP_GPU_ANISO": "1"})):
        output = tmp_path / f"{label}.raw"
        result = render_compatibility_fixture("gpu-mip-scene-warp", output, **options)
        assert result.returncode == 0, result.stderr
        if label == "aniso":
            assert "inactive without RECOMP_GPU_MIPS=1" in result.stderr
        images.append(output.read_bytes())
    assert images[0] == images[1] == images[2]


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize(("mips", "approximate"), [("0", "0"), ("1", "0"), ("1", "1")])
def test_sampled_mips_filters_clamps_bias_and_rewrites(tmp_path, device, decoder, mips, approximate):
    output = tmp_path / "mip-scene.raw"
    result = render_compatibility_fixture(
        f"gpu-mip-scene-{decoder}-{device}", output,
        RECOMP_GPU_MIPS=mips, RECOMP_GPU_TEX_CACHE_APPROX=approximate,
    )
    assert result.returncode == 0, result.stderr
    assert "mipmap scene drawn" in result.stdout
    if mips == "1":
        assert "render-target alias is level 0 only" in result.stderr
    image = output.read_bytes()
    assert len(image) == SIZE * SIZE * 4
    red, green, blue, yellow, cyan = (
        (255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255),
        (255, 255, 0, 255), (0, 255, 255, 255),
    )
    top = ([red] * 9 if mips == "0" else
           [blue, red, green, yellow, yellow, (128, 128, 128, 255),
            cyan, green, (128, 255, 128, 255)])
    samples = [(2 + 7 * i + 2, 3, color) for i, color in enumerate(top)]
    samples += [
        (4, 11, red if mips == "0" else green),  # signed negative bias
        (4, 24, (128, 128, 0, 255) if mips == "0" else green),
        (16, 24, (128, 128, 0, 255)),
        (30, 20, red if mips == "0" else yellow),
        (37, 20, red if mips == "0" else (128, 255, 128, 255)),
        (4, 35, red if mips == "0" else green),
        (11, 35, red if mips == "0" else yellow),
        (18, 35, (153, 51, 204, 255)),
    ]
    for x, y, expected in samples:
        actual = fixture_pixel(image, x, y)
        assert max(abs(a - b) for a, b in zip(actual, expected)) <= 2, (x, y, actual, expected)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("mips", ["0", "1"])
def test_sampled_cube_mips_and_last_face_rewrite(tmp_path, device, decoder, mips):
    output = tmp_path / "mip-cube.raw"
    result = render_compatibility_fixture(
        f"gpu-mip-cube-{decoder}-{device}", output, RECOMP_GPU_MIPS=mips,
    )
    assert result.returncode == 0, result.stderr
    assert "mipmap cube scene drawn" in result.stdout
    image = output.read_bytes()
    assert len(image) == SIZE * SIZE * 4
    expected = ([(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255),
                 (255, 255, 0, 255), (255, 0, 255, 255), (0, 255, 255, 255),
                 (0, 255, 255, 255)] if mips == "0" else
                [((i + 1) * 20, (i + 1) * 15, 180, 255) for i in range(6)] +
                [(255, 255, 255, 255)])
    for i, color in enumerate(expected):
        actual = fixture_pixel(image, 4 + 8 * i, 13)
        assert max(abs(a - b) for a, b in zip(actual, color)) <= 2, (i, actual, color)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("decoder", ["compute", "software-texture"])
@pytest.mark.parametrize("mips", ["0", "1"])
def test_mip_selection_tracks_physical_render_scale(tmp_path, device, decoder, mips):
    output = tmp_path / "scaled-mip.raw"
    result = render_compatibility_fixture(
        f"gpu-mip-scene-{decoder}-scale2-{device}", output, RECOMP_GPU_MIPS=mips,
    )
    assert result.returncode == 0, result.stderr
    image = output.read_bytes()
    assert len(image) == SIZE * SIZE * 4
    red, green, blue, yellow = ((255, 0, 0, 255), (0, 255, 0, 255),
                                (0, 0, 255, 255), (255, 255, 0, 255))
    expected = ([red] * 9 if mips == "0" else
                [green, red, green, yellow, blue, (0, 128, 128, 255),
                 green, green, (128, 255, 128, 255)])
    for i, color in enumerate(expected):
        actual = fixture_pixel(image, 4 + 7 * i, 3)
        assert max(abs(a - b) for a, b in zip(actual, color)) <= 2, (i, actual, color)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_upscale_bias_selects_the_mips_of_the_output_size(tmp_path, device):
    """960 rendered lines for a 1920-line picture pick the levels 1920 lines would."""
    def scene(name, mode, **options):
        output = tmp_path / f"{name}.raw"
        result = render_compatibility_fixture(mode, output, **options)
        assert result.returncode == 0, result.stderr
        assert "mipmap scene drawn" in result.stdout
        return output.read_bytes(), result.stderr

    probes = [(4 + 7 * i, 3) for i in range(9)] + [(4, 11), (32, 22), (39, 22), (4, 35), (18, 35)]
    plain, _ = scene("plain", f"gpu-mip-scene-scale2-{device}", RECOMP_GPU_MIPS="1")
    full, _ = scene("full", f"gpu-mip-scene-{device}", RECOMP_GPU_MIPS="1", RECOMP_GPU_SCALE="4")
    biased, log = scene("biased", f"gpu-mip-scene-bias-on-scale2-{device}",
                        RECOMP_GPU_MIPS="1", RECOMP_GPU_UPSCALE_MIP_BIAS="auto")
    assert "upscaling LOD bias auto applies while the picture is enlarged" in log
    assert "upscaling LOD bias -1.000: render scale 2.000 for a 1920-line picture" in log
    for x, y in probes:
        actual, expected = fixture_pixel(biased, x, y), fixture_pixel(full, x, y)
        assert max(abs(a - b) for a, b in zip(actual, expected)) <= 2, (x, y, actual, expected)
    assert any(fixture_pixel(biased, *at) != fixture_pixel(plain, *at) for at in probes)
    # Without mipmaps there is no level to choose, and the option says so.
    single, _ = scene("single", f"gpu-mip-scene-scale2-{device}")
    inactive, log = scene("inactive", f"gpu-mip-scene-bias-off-scale2-{device}",
                          RECOMP_GPU_UPSCALE_MIP_BIAS="auto")
    assert "upscaling LOD bias auto is inactive without RECOMP_GPU_MIPS=1" in log
    assert inactive == single


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("alias", ["depth", "stencil"])
def test_mipmaps_preserve_existing_surface_alias_behavior(tmp_path, device, alias):
    images = []
    for mips in ("0", "1"):
        output = tmp_path / f"{alias}-{mips}.raw"
        probe = "-mip-probe" if alias == "stencil" else ""
        result = render_compatibility_fixture(
            f"gpu-{alias}{probe}-{device}", output, RECOMP_GPU_MIPS=mips,
        )
        assert result.returncode == 0, result.stderr
        if mips == "1":
            assert f"multi-level {alias} alias unsupported; texture rejected" in result.stderr
        images.append(output.read_bytes())
    assert images[0] == images[1]


@pytest.mark.parametrize("mips", ["0", "1"])
@pytest.mark.parametrize("decode", ["0", "1"])
def test_invalid_p8_index_in_final_cube_mip(tmp_path, mips, decode):
    result = render_compatibility_fixture(
        "mip-p8-invalid-warp", tmp_path / "unused.raw",
        RECOMP_GPU_MIPS=mips, RECOMP_GPU_TEX_DECODE=decode,
    )
    if mips == "0":
        assert result.returncode == 0, result.stderr
        assert "P8 level zero remained valid" in result.stdout
    else:
        assert result.returncode != 0
        assert "P8 index 32 exceeds 32-entry palette at stage 0" in result.stderr


@pytest.mark.parametrize("option", ["RECOMP_GPU_MIPS", "RECOMP_GPU_ANISO"])
def test_invalid_mip_options_are_rejected(tmp_path, option):
    result = render_compatibility_fixture(
        "mipmaps-warp", tmp_path / "unused.raw", **{option: "invalid"},
    )
    assert result.returncode != 0
    assert f"{option} must be 0 or 1" in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_native_bc_upload_matches_cpu_with_stale_pitch_and_cube_mips(device, tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    images = []
    for mode in ("cpu-bc", f"gpu-bc-{device}"):
        output = tmp_path / f"{mode}.raw"
        result = subprocess.run(
            [D3D11_EXE, str(XBE), mode, str(output)],
            capture_output=True, text=True, check=False, timeout=120, env=env,
        )
        assert result.returncode == 0, result.stderr
        assert "BC scene drawn" in result.stdout
        data = output.read_bytes()
        assert len(data) == SIZE * SIZE * 4
        images.append(data)
        if mode.startswith("gpu"):
            for fmt in ("0C", "0E", "0F"):
                assert re.search(rf"\[GPU-TEX\] new BC .*format=0x{fmt} "
                                 r"16x16 pitch=0 faces=1 levels=1", result.stderr), result.stderr
                assert re.search(rf"\[GPU-TEX\] new BC .*format=0x{fmt} "
                                 r"16x16 pitch=0 faces=6 levels=5", result.stderr), result.stderr

    colors = [(255, 255, 255), (255, 0, 0), (0, 255, 0), (0, 0, 255),
              (255, 255, 0), (255, 0, 255), (0, 255, 255)]
    for row, alpha in enumerate((255, 170, 128)):
        for column, rgb in enumerate(colors):
            left = 1 if column == 0 else 10 + (column - 1) * 9
            for y in range(3 + row * 12, 8 + row * 12):
                for x in range(left + 1, left + 6):
                    offset = (y * SIZE + x) * 4
                    pixels = [(data[offset + 2], data[offset + 1], data[offset], data[offset + 3])
                              for data in images]
                    assert pixels[0] == (*rgb, alpha), (row, column, x, y, pixels)
                    assert pixels[1] == pixels[0], (row, column, x, y, pixels)


def render_frames(mode, output, frame_count, extra_env=None):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    if extra_env:
        env.update(extra_env)
    result = subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(output)],
        capture_output=True, text=True, check=False, timeout=120, env=env,
    )
    assert result.returncode == 0, result.stderr
    data = output.read_bytes()
    frame_bytes = SIZE * SIZE * 4
    assert len(data) == frame_count * frame_bytes
    return [data[i:i + frame_bytes] for i in range(0, len(data), frame_bytes)], result


def rgb_at(frame, x, y):
    offset = (y * SIZE + x) * 4
    return frame[offset + 2], frame[offset + 1], frame[offset]


def rgba_at(frame, x, y):
    offset = (y * SIZE + x) * 4
    return frame[offset + 2], frame[offset + 1], frame[offset], frame[offset + 3]


@pytest.mark.parametrize("overlay", [False, True])
def test_cpu_written_framebuffer_survives_gpu_scaling_and_overlays(overlay, tmp_path):
    suffix = "-overlay" if overlay else ""
    modes = [
        f"cpu-cpu-frame{suffix}",
        f"gpu-cpu-frame{suffix}-warp",
        f"gpu-cpu-frame{suffix}-scale2-warp",
    ]
    for mode in modes:
        frames, result = render_frames(mode, tmp_path / f"{mode}.raw", 1)
        assert "CPU framebuffer frames 1" in result.stdout
        frame = frames[0]
        assert rgb_at(frame, 8, 32) == (0xC0, 0x40, 0x20), mode
        assert rgb_at(frame, 56, 32) == (0x40, 0xC0, 0x20), mode
        assert rgb_at(frame, 32 if overlay else 40, 32) == (
            (0xFF, 0x20, 0x20) if overlay else (0x40, 0xC0, 0x20)
        ), mode


@pytest.mark.skipif(not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1")
@pytest.mark.parametrize("vertex", ["vsh", "cpuvsh"])
def test_programmable_near_plane_can_hide_hud_and_glow_together(vertex, tmp_path):
    results = {}
    for enabled in (False, True):
        frames, result = render_frames(
            f"gpu-near-hud-{vertex}-hardware", tmp_path / f"near-{enabled}.raw", 2,
            {"RECOMP_PROGRAM_NEAR_ZERO": "1" if enabled else "0"},
        )
        assert "HUD and glow near-plane frames 2" in result.stdout
        assert "[GPU-D3D11] hardware device ready" in result.stderr
        if vertex == "vsh":
            checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
            assert checks and all(int(differ) == 0 for _, differ in checks), result.stderr
        results[enabled] = frames

    for enabled, frames in results.items():
        for index, frame in enumerate(frames):
            visible = enabled or index == 1
            background = (0xA0, 0xA0, 0xA0) if visible else (0x60, 0x60, 0x60)
            assert rgb_at(frame, 32, 32) == background
            assert rgb_at(frame, 10, 10) == ((255, 0, 0) if visible else background)
            assert rgb_at(frame, 50, 10) == (0, 255, 0)
            assert rgb_at(frame, 50, 50) == (
                (0, 0, 255) if not enabled and index == 1 else background
            )


@pytest.mark.parametrize("vertex", ["vsh", "cpuvsh"])
@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_hud_safe_near_plane_suppresses_zero_depth_additive_glow(vertex, device, tmp_path):
    frames, result = render_frames(
        f"gpu-near-hud-{vertex}-{device}", tmp_path / f"near-hud-{vertex}-{device}.raw", 2,
        {"RECOMP_PROGRAM_NEAR_ZERO": "hud"},
    )
    assert "HUD and glow near-plane frames 2" in result.stdout
    assert "HUD-safe programmable near plane enabled" in result.stderr
    if device == "hardware":
        assert "[GPU-D3D11] hardware device ready" in result.stderr
    for frame in frames:
        assert rgb_at(frame, 32, 32) == (0x60, 0x60, 0x60)
        assert rgb_at(frame, 10, 10) == (255, 0, 0)
        assert rgb_at(frame, 50, 10) == (0, 255, 0)
        assert rgb_at(frame, 50, 50) == (0x60, 0x60, 0x60)


@pytest.mark.parametrize("clip", ["gs", "hardware"])
@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_program_triangle_behind_the_eye_clips_colours_in_clip_space(clip, device, tmp_path):
    # The reference is the same back end fed by the CPU clipper (programs on
    # the CPU), which shows no fog-coloured ground in the title. The CPU
    # rasteriser is not: it interpolates colours perspective-correctly.
    cpu, _ = render_frames(f"gpu-cpuvsh-wplane-{device}", tmp_path / "cpuvsh.raw", 1)
    gpu, result = render_frames(
        f"gpu-wplane-vsh-{device}", tmp_path / f"gpu-{clip}.raw", 1,
        {"RECOMP_GPU_VSH_GS_CLIP": "1" if clip == "gs" else "0"},
    )
    assert "w-plane frame 1" in result.stdout
    assert_vsh_verification(result)
    if device == "hardware":
        assert "[GPU-D3D11] hardware device ready" in result.stderr
    cpu, gpu = cpu[0], gpu[0]
    # Inside the clipped wedge, away from its edges: 0.6 throughout.
    inside = [(x, y) for y in range(30, 64, 4) for x in range(26, 39, 4)]
    for x, y in inside:
        assert abs(rgb_at(cpu, x, y)[0] - 153) <= 1, (x, y, rgb_at(cpu, x, y))
    worst = max(abs(rgb_at(gpu, x, y)[0] - 153) for x, y in inside)
    if clip == "gs":
        assert worst <= 1, [(x, y, rgb_at(gpu, x, y)) for x, y in inside]
    else:
        # The hardware clipper's extrapolation, kept as the reason for the
        # geometry shader: the bottom rows fall well below 0.6.
        assert worst > 30, [(x, y, rgb_at(gpu, x, y)) for x, y in inside]
    assert rgb_at(gpu, 32, 10) == rgb_at(cpu, 32, 10) == (0, 0, 0)


@pytest.mark.parametrize("mode", [
    "gpu-clear-warp",
    "gpu-clear-scale2-warp",
    "gpu-clear-vsh-warp",
    "gpu-clear-vertical-warp",
    pytest.param("gpu-clear-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("gpu-clear-vsh-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_rectangular_clears_preserve_channels_depth_stencil_and_draw_state(mode, tmp_path):
    frames, result = render_frames(mode, tmp_path / "clear.raw", 16)
    assert "rectangular clear frames 16" in result.stdout
    if "vsh" in mode:
        checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
        assert checks and all(int(differ) == 0 for _, differ in checks), result.stderr

    black, green = (0, 0, 0, 255), (0, 255, 0, 255)
    for y in range(SIZE):
        for x in range(SIZE):
            in_depth_rect = 16 <= x < 32 and 16 <= y < 32
            in_channels = 10 <= x < 20 and 20 <= y < 30
            in_green_channel = 20 <= x < 30 and 20 <= y < 30
            masked = ((0xCC, 0x20, 0x77, 0x66) if in_channels else
                      (0x10, 0x44, 0x30, 0x7F) if in_green_channel else
                      (0x10, 0x20, 0x30, 0x7F))
            small_window = x < 4 and y < 4
            red_rect = 10 <= x < 20 and 10 <= y < 20
            blue_rect = 40 <= x < 48 and 40 <= y < 48
            expected = [
                (0x11, 0x22, 0x33, 0xAA),
                black if y < 8 or y >= 56 else green,
                masked,
                (0x55, *masked[1:]),
                (0xF0, 0xA0, 0, 255) if x >= 60 and y >= 60 else (0x10, 0x10, 0x10, 255),
                green,
                black if in_depth_rect else green,
                green,
                green if in_depth_rect else black,
                black if in_depth_rect else green,
                (0xEE, 0xEE, 0xEE, 255) if 6 <= x < 14 and 10 <= y < 16
                else (0x22, 0x33, 0x44, 255),
                (0xEE, 0xEE, 0xEE, 255) if 6 <= x < 14 and 5 <= y < 8
                else (0x22, 0x33, 0x44, 255),
                (0, 0, 255, 255) if blue_rect else (0x33, 0x44, 0x55, 255),
                black if in_depth_rect else green,
                green if small_window else (255, 0, 0, 255) if red_rect else black,
                (255, 0, 0, 255) if small_window else (0, 0, 255, 255) if blue_rect else black,
            ]
            for frame, color in enumerate(expected):
                assert rgba_at(frames[frame], x, y) == color, (mode, frame, x, y, color)


@pytest.mark.parametrize(("cpu_mode", "gpu_mode"), [
    ("cpu-clip", "gpu-clip-warp"),
    ("cpu-clip", "gpu-clip-scale2-warp"),
    ("cpu-clip-vsh", "gpu-clip-vsh-warp"),
    ("cpu-clip-vsh", "gpu-clip-cpuvsh-warp"),
    ("cpu-clip-vsh", "gpu-clip-vsh-scale2-warp"),
    pytest.param("cpu-clip", "gpu-clip-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("cpu-clip-vsh", "gpu-clip-vsh-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_window_clip_on_base_extended_and_gpu_vertex_paths(tmp_path, cpu_mode, gpu_mode):
    cpu, _ = render_frames(cpu_mode, tmp_path / "cpu-clip.raw", 18)
    gpu, result = render_frames(gpu_mode, tmp_path / "gpu-clip.raw", 18)
    assert "window clip frames 18" in result.stdout
    if "vsh" in gpu_mode and "cpuvsh" not in gpu_mode:
        checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
        assert checks and all(int(differ) == 0 for _, differ in checks), result.stderr

    black, white = (0, 0, 0), (255, 255, 255)
    for y in range(SIZE):
        for x in range(SIZE):
            first = 4 <= x <= 11 and 4 <= y <= 11
            second = 20 <= x <= 27 and 4 <= y <= 11
            eight = 20 <= y <= 22 and any(2 + 7 * i <= x <= 4 + 7 * i for i in range(8))
            expected = [
                white,
                (0x11, 0x22, 0x33),
                white if first else black,
                white if first or second else black,
                black if first or second else white,
                (255, 0, 0) if first else (0, 255, 0) if second else black,
                white if 8 <= x <= 15 and 5 <= y <= 7 else black,
                white if 8 <= x <= 15 and 10 <= y <= 15 else black,
                white if eight else black,
                black if eight else white,
                black,
                white,
                white if (x, y) in ((0, 0), (63, 63)) else black,
                black if (x, y) in ((0, 0), (63, 63)) else white,
                white if (x >= 60 and y >= 60) or (3 <= x <= 6 and 30 <= y <= 35) else black,
                white if (10 <= x <= 20 and 10 <= y <= 20) or
                         (15 <= x <= 25 and 15 <= y <= 25) else black,
                white if 10 <= x <= 19 and 10 <= y <= 19 else (0, 255, 0),
                (0, 255, 0) if 10 <= x <= 19 and 10 <= y <= 19 else black,
            ]
            for frame, color in enumerate(expected):
                # The CPU reference does not model stencil; the second draw
                # is therefore green everywhere in the stencil-only case.
                cpu_color = (0, 255, 0) if frame == 17 else color
                assert rgb_at(cpu[frame], x, y) == cpu_color, (cpu_mode, frame, x, y, cpu_color)
                assert rgb_at(gpu[frame], x, y) == color, (gpu_mode, frame, x, y, color)


@pytest.mark.parametrize("mode", [
    "gpu-depth-warp",
    "gpu-depth-vsh-warp",
    pytest.param("gpu-depth-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("gpu-depth-vsh-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_depth_alias_shadow_comparisons_and_layout_guards(mode, tmp_path):
    frames, result = render_frames(mode, tmp_path / "depth.raw", 45)
    assert "depth texture frames 45" in result.stdout
    assert "depth texture alias rejected" in result.stderr
    assert "depth ownership rejected" in result.stderr
    assert "dirty depth transition to unsupported layout" in result.stderr
    assert "depth texture stage mode 3 is unsupported" in result.stderr
    assert "depth cube textures are unsupported" in result.stderr
    if "vsh" in mode:
        checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
        assert checks and all(int(differ) == 0 for _, differ in checks), result.stderr
    # Frame 38's inline quad samples PROJECT3D on the extended path
    # (xboxrecomp #359 transforms inline vertices in fixed-function mode).
    white_frames = {0, 6, 7, 8, 9, 11, 13, 15, 17, 20, 21, 24, 25, 26, 28, 29, 38, 43}
    for frame, image in enumerate(frames):
        expected = (255, 255, 255) if frame in white_frames else (0, 0, 0)
        expected_alpha = 255 if frame in white_frames or frame >= 30 else 0
        for y in range(2, SIZE - 2):
            for x in range(2, SIZE - 2):
                color = ((255, 255, 255) if (x >= SIZE // 2 if frame == 40
                                             else x < SIZE // 2) else (0, 0, 0)
                         ) if frame in (40, 41) else expected
                alpha = (255 if x >= SIZE // 2 else 0) if frame == 40 else expected_alpha
                assert rgb_at(image, x, y) == color, (mode, frame, x, y, color)
                assert image[(y * SIZE + x) * 4 + 3] == alpha, (mode, frame, x, y)


OFFSET_DEVICES = [
    "cpu", "cpu-vsh", "gpu-warp", "gpu-vsh-warp",
    pytest.param("gpu-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("gpu-vsh-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
]


def assert_flat_frames(frames, colors, label):
    for frame, (image, color) in enumerate(zip(frames, colors, strict=True)):
        wrong = [(x, y, rgb_at(image, x, y)) for y in range(2, SIZE - 2)
                 for x in range(2, SIZE - 2) if rgb_at(image, x, y) != color]
        assert not wrong, (label, frame, len(wrong), wrong[0], color)


@pytest.mark.parametrize("device", OFFSET_DEVICES)
def test_polygon_offset_keeps_a_shadow_caster_out_of_its_own_shadow(device, tmp_path):
    kind, rest = device.split("-", 1) if "-" in device else (device, "")
    frames, result = render_frames(
        f"{kind}-depth-offset-map-{rest}", tmp_path / "offset-map.raw", 8)
    assert "offset shadow-map frames 8" in result.stdout
    lit, dark = (255, 255, 255), (0, 0, 0)
    assert_flat_frames(frames, (lit, lit, dark, dark, lit, dark, lit, lit), device)


@pytest.mark.parametrize("device", OFFSET_DEVICES)
def test_shadow_map_without_a_color_surface_is_cleared(device, tmp_path):
    kind, rest = device.split("-", 1) if "-" in device else (device, "")
    frames, result = render_frames(
        f"{kind}-depth-only-map-{rest}", tmp_path / "depth-only-map.raw", 6)
    assert "depth-only map frames 6" in result.stdout
    lit, dark = (255, 255, 255), (0, 0, 0)
    assert_flat_frames(frames, (dark, lit, dark, lit, dark, lit), device)


@pytest.mark.parametrize("scale", ["", "-scale2"])
@pytest.mark.parametrize("device", OFFSET_DEVICES)
def test_polygon_offset_shows_a_mark_on_a_sloped_wall(device, scale, tmp_path):
    if scale and device.startswith("cpu"):
        pytest.skip("the CPU renderer has no render scale")
    kind, rest = device.split("-", 1) if "-" in device else (device, "")
    frames, result = render_frames(
        f"{kind}-offset-decal{scale}-{rest}", tmp_path / "offset-decal.raw", 8,
        {"RECOMP_CULL_FACE": "1"})
    assert "offset decal frames 8" in result.stdout
    mark, wall = (255, 255, 255), (0, 0, 255)
    assert_flat_frames(frames, (mark, wall, wall, mark, wall, wall, mark, wall), device)


def test_invalid_depth_texture_option_is_rejected(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-depth-invalid", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_DEPTH_TEXTURE must be 0 or 1" in result.stderr


@pytest.mark.parametrize("mode", [
    "gpu-stencil-warp",
    "gpu-stencil-vsh-warp",
    pytest.param("gpu-stencil-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("gpu-stencil-vsh-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_packed_depth_alias_tracks_gpu_stencil_and_all_color_channels(mode, tmp_path):
    frames, result = render_frames(mode, tmp_path / "stencil.raw", 13)
    assert "packed depth frames 13" in result.stdout
    assert "depth texture alias rejected" in result.stderr
    assert "depth ownership rejected" in result.stderr
    if "vsh" in mode:
        checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
        assert checks and int(checks[-1][0]) > 0
        assert all(int(differ) == 0 for _, differ in checks), result.stderr
    for y in range(2, SIZE - 2):
        for x in range(2, SIZE - 2):
            left = x < SIZE // 2
            expected = [
                (0x12, 0x34, 0x56, 0x00) if left else (0x89, 0xAB, 0xCD, 0x5F),
                (0xC0, 0x40, 0x80, 0x7B),
                (0xC0, 0x40, 0x80, 0x5F if left else 0x7B),
                (0xC0, 0x40, 0x80, 0x5F if left else 0x7B),
                (0xC0, 0x40, 0x80, 0x5F if left else 0x7B),
                (0xC0, 0x40, 0x80, 0x33 if left else 0x7B),
                (0xC0, 0x40, 0x80, 0x57),
                (0x11, 0x22, 0x33, 0x44),
                (0, 0, 0, 255),
                (0, 0, 0, 255),
                (0, 0, 0, 255),
                (0x44, 0x55, 0x66, 0xFF),
                (0x44, 0x55, 0x66, 0xFF),
            ]
            for frame, color in enumerate(expected):
                actual = rgba_at(frames[frame], x, y)
                assert max(abs(a - b) for a, b in zip(actual, color)) <= 1, (
                    mode, frame, x, y, actual, color
                )
                if frame != 6:
                    assert actual[3] == color[3], (mode, frame, x, y, actual, color)


@pytest.mark.parametrize("mode", [
    "cpu-stencil-test-off",
    "gpu-stencil-test-off-warp",
    "gpu-stencil-test-off-vsh-warp",
    pytest.param("gpu-stencil-test-off-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_no_depth_is_written_while_the_depth_test_is_off(mode, tmp_path):
    frames, result = render_frames(mode, tmp_path / "test-off.raw", 2)
    assert "depth-test-off frames 2" in result.stdout
    kept, written = (0x40, 0x80, 0x00, 0xC0), (0, 0, 0, 0)
    for y in range(2, SIZE - 2):
        for x in range(2, SIZE - 2):
            quarter = x < SIZE // 2 and y < SIZE // 2
            for frame, color in enumerate((kept, written if quarter else kept)):
                actual = rgba_at(frames[frame], x, y)
                assert max(abs(a - b) for a, b in zip(actual, color)) <= 1, (
                    mode, frame, x, y, actual, color
                )


@pytest.mark.parametrize("mode", [
    "cpu-focus-blur",
    "gpu-focus-blur-warp",
    "gpu-focus-blur-vsh-warp",
    "gpu-focus-blur-base-warp",
    "gpu-focus-blur-scale2-warp",
    pytest.param("gpu-focus-blur-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("gpu-focus-blur-scale2-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_focus_blur_reads_the_drawn_depth_by_default(mode, tmp_path):
    # The zoom's depth of field reads the depth buffer as a color texture. No
    # option is on: guest memory holds something else, which must not be read.
    frames, result = render_frames(mode, tmp_path / "blur.raw", 12,
                                   {"RECOMP_HEAP_RECLAIM": "1"})
    assert "focus-blur frames 12" in result.stdout
    cpu = mode.startswith("cpu")
    stale, newer = 0x5A6B7C8D, 0xFF102030

    def argb(word):
        return (word >> 16) & 255, (word >> 8) & 255, word & 255, word >> 24

    for y in range(2, SIZE - 2):
        for x in range(2, SIZE - 2):
            left = x < SIZE // 2
            # The CPU renderer keeps no stencil; Direct3D 11 reads the real one.
            stencil = 0 if cpu else 0x7B
            depth = (0x5566AA00 if left else 0xC0408000) | stencil
            expected = [
                (0x12345600 if left else 0xC0408000) | stencil,
                (0xFF345600 if left else 0xFF408000) | stencil,
                depth,
                (0x12FE0000 if left else 0x13FE0000) | stencil,
                0x5566AA00 | stencil,
                # The CPU renderer answers with the depth it once drew there.
                depth if cpu else newer,
                depth if cpu else stale,
                # It also ignores the texture's pitch.
                0x5566AA00 if cpu else stale,
                # And it keeps the 24-bit format the address had first.
                0x00400000 if cpu else stale,
                0x00000100 | stencil,
                (0x5566AA00 if left else 0x00000100) if cpu else newer,
                (0x5566AA00 if left else 0x00000100) if cpu else newer,
            ]
            for frame, word in enumerate(expected):
                actual = rgba_at(frames[frame], x, y)
                assert max(abs(a - b) for a, b in zip(actual, argb(word))) <= 1, (
                    mode, frame, x, y, actual, argb(word)
                )


def shadow_on_ground(case, scale):
    """How lit each pixel of a ground-shadow frame is, from the scene's description."""
    x0, y0, x1, y1, func, nearest, address, move, step, border = case
    size, far, near = SIZE * scale, 0x400201, 0x4001F0
    x0, y0, x1, y1 = (edge * scale for edge in (x0, y0, x1, y1))

    def wrapped(c, mode):
        if 0 <= c < size:
            return c
        if mode == 1:
            return c % size
        if mode == 2:
            return min(c % (2 * size), 2 * size - 1 - c % (2 * size))
        return None if mode == 4 and border >= 0 else min(max(c, 0), size - 1)

    def lit(column, row):
        column, row = wrapped(column, address & 15), wrapped(row, address >> 8)
        depth = border if None in (column, row) else 0xFFFFFF
        if None not in (column, row) and x0 <= column < x1 and y0 <= row < y1:
            depth = far if row < (y0 + y1) / 2 else near
        return (False, depth < far, depth == far, depth <= far, depth > far, depth != far,
                depth >= far, True)[func]

    def weights(at):
        if nearest:
            return ((floor(at), 1.0),)
        low = floor(at - 0.5)
        return (low, low + 1 - (at - 0.5)), (low + 1, at - 0.5 - low)

    def pixel(x, y):
        return sum(lit(column, row) * a * b
                   for row, b in weights(((y + 0.5) / scale * step + move / 2) * scale)
                   for column, a in weights(((x + 0.5) / scale * step + move) * scale))

    return [[sum(pixel(x * scale + i, y * scale + j) for i in range(scale) for j in range(scale))
             / scale ** 2 for x in range(SIZE)] for y in range(SIZE)]


@pytest.mark.parametrize("mode", [
    "cpu-ground-shadow",
    "cpu-ground-shadow-vsh",
    "gpu-ground-shadow-warp",
    "gpu-ground-shadow-vsh-warp",
    "gpu-ground-shadow-scale2-warp",
    pytest.param("gpu-ground-shadow-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("gpu-ground-shadow-scale2-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_characters_cast_shadows_on_the_ground_by_default(mode, tmp_path):
    # A character's shadow map is depth drawn by the GPU, compared by the draw that
    # darkens the ground. No option is on: guest memory would leave all of it lit.
    frames, result = render_frames(mode, tmp_path / "shadow.raw", 24,
                                   {"RECOMP_HEAP_RECLAIM": "1"})
    cases = [line.split()[2:] for line in result.stdout.splitlines()
             if line.startswith("ground-shadow case")]
    assert len(cases) == 24
    for index, words in enumerate(cases):
        case = [float(word) for word in words[:4]] + [int(words[4]), int(words[5])] + [
            int(words[6], 16), float(words[7]), float(words[8]), int(words[9])]
        expected = shadow_on_ground(case, 2 if "scale2" in mode else 1)
        for y in range(SIZE):
            for x in range(SIZE):
                actual = rgba_at(frames[index], x, y)
                color = tuple(part * expected[y][x] for part in (0x80, 0xC0, 0x40, 0xFF))
                assert max(abs(a - b) for a, b in zip(actual, color)) <= 2, (
                    mode, index, x, y, actual, color
                )


@pytest.mark.parametrize("mode", [
    "cpu-stencil-color",
    "gpu-stencil-color-warp",
    "gpu-stencil-color-vsh-warp",
    pytest.param("gpu-stencil-color-hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_depth_read_as_linear_color_matches_cpu_word(mode, tmp_path):
    frames, result = render_frames(mode, tmp_path / "stencil-color.raw", 5)
    assert "colour-format depth frames 5" in result.stdout
    left_word, right_word, cleared = 0x12345600, 0x89ABCD5F, 0xC040807B

    def argb(word, alpha=None):
        # The A8R8G8B8 decode of the guest word, as RGBA.
        a = word >> 24 if alpha is None else alpha
        return ((word >> 16) & 255, (word >> 8) & 255, word & 255, a)

    def rgba41(word):
        return (word >> 24, (word >> 16) & 255, (word >> 8) & 255, word & 255)

    for y in range(2, SIZE - 2):
        for x in range(2, SIZE - 2):
            seeded = left_word if x < SIZE // 2 else right_word
            expected = [
                argb(seeded),
                argb(seeded, 255),
                rgba41(seeded),
                # The CPU rasterizer does not keep stencil, so its clear
                # leaves the stencil byte zero.
                argb(cleared & ~0xFF if mode.startswith("cpu") else cleared),
                argb(0x11223344),
            ]
            for frame, color in enumerate(expected):
                actual = rgba_at(frames[frame], x, y)
                assert max(abs(a - b) for a, b in zip(actual, color)) <= 1, (
                    mode, frame, x, y, actual, color
                )


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("vertex", ["", "-vsh"])
@pytest.mark.parametrize("alias", ["stencil", "stencil-depth"])
@pytest.mark.parametrize("probe", ["pass", "draw"])
def test_packed_depth_guest_writes_and_ownership(device, vertex, alias, probe, tmp_path):
    # pass: a depth surface's guest bytes are probed once per NV2A pass (the
    # default); draw: on every use (RECOMP_GPU_DEPTH_PROBE=draw). The scene
    # runs a pass after each guest write, and checks that a write within one
    # pass is only seen at the next one unless every use probes.
    mode = f"gpu-ownership-{alias}{vertex}-{device}"
    frames, result = render_frames(mode, tmp_path / "ownership.raw", 9,
                                   {"RECOMP_GPU_DEPTH_PROBE": probe})

    assert "depth ownership frames 9" in result.stdout
    assert "depth ownership rejected" in result.stderr
    expected = [
        (0x11, 0x22, 0x33, 0x44),
        None,
        (0xA1, 0xB2, 0xC3, 0xD4),
        (0x19, 0x33, 0x4D, 0xFF),
        (0xDE, 0xAD, 0xBE, 0xEF),
        (0x19, 0x33, 0x4D, 0xFF),
        (0x24, 0x68, 0xAC, 0x5A),
        (0x77, 0x88, 0x99, 0xAA),
        (0xFF, 0x33, 0x44, 0x55),
    ]
    for y in range(2, SIZE - 2):
        for x in range(2, SIZE - 2):
            for frame, color in enumerate(expected):
                if frame == 1:
                    color = ((0x55, 0x66, 0x77, 0x88) if x < SIZE // 2
                             else (0x11, 0x22, 0x33, 0x44))
                actual = rgba_at(frames[frame], x, y)
                assert max(abs(a - b) for a, b in zip(actual, color)) <= 1, (
                    mode, frame, x, y, actual, color
                )
                assert actual[3] == color[3], (mode, frame, x, y, actual, color)


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_stencil_alias_without_depth_texture_rejects_shadow_maps(device, tmp_path):
    # The stencil alias brings 0x2E depth sampling with it; an explicit
    # RECOMP_GPU_DEPTH_TEXTURE=0 keeps the earlier rejection.
    _, result = render_frames(f"gpu-ownership-stencil-{device}", tmp_path / "ownership.raw", 9,
                              {"RECOMP_GPU_DEPTH_TEXTURE": "0"})
    assert "depth ownership frames 9" in result.stdout
    assert "0x2E textures over tracked depth are rejected" in result.stderr


GLARE_CASES = [
    ((0x20, 0x20, 0x20), 0xFF, 0xC0, False),
    ((0xA0, 0xA0, 0xA0), 0xFF, 0xC0, False),
    ((0xA0, 0xA0, 0xA0), 0xFF, 0x40, True),
    ((0xE0, 0xE0, 0xE0), 0xFF, 0xC0, True),
    ((0xA0, 0xA0, 0xA0), 0xFF, 0xA1, False),
    ((0xA0, 0xA0, 0xA0), 0xFF, 0x9F, True),
    ((0xE0, 0x20, 0x10), 0xFF, 0x60, False),
    ((0xE0, 0x20, 0x10), 0xFF, 0x50, True),
    ((0xA0, 0xA0, 0xA0), 0x80, 0x40, True),
]



def glare_pixels(color, alpha, passes):
    bright = tuple((value * alpha + 127) // 255 if passes else 0 for value in color)
    composite = tuple(min(255, base + glow) for base, glow in zip(color, bright))
    return bright, composite


@pytest.mark.parametrize(("device", "vertex_program"), [
    ("warp", False),
    ("warp", True),
    pytest.param("hardware", False, marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
    pytest.param("hardware", True, marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
@pytest.mark.parametrize("depth_texture", [False, True])
def test_traced_glare_threshold_respects_alias_ownership(
    device, vertex_program, depth_texture, tmp_path
):
    vertex = "-vsh" if vertex_program else ""
    depth = "-depth" if depth_texture else ""
    baseline, baseline_result = render_frames(
        f"gpu-glare{depth}{vertex}-{device}", tmp_path / "baseline.raw", 18
    )
    aliased, result = render_frames(
        f"gpu-glare-stencil{depth}{vertex}-{device}", tmp_path / "alias.raw", 18
    )
    assert "glare threshold frames 18" in result.stdout
    assert ("texture overlaps GPU-owned depth with an unsupported format or address" in
            baseline_result.stderr) is depth_texture
    if vertex_program:
        checks = re.findall(r"\[VSH-VERIFY\] (\d+) batches checked, (\d+) differ", result.stderr)
        assert checks and all(int(differ) == 0 for _, differ in checks), result.stderr
    for case, (color, alpha, stencil, passes) in enumerate(GLARE_CASES):
        for frames, uses_gpu_stencil in ((baseline, False), (aliased, True)):
            if depth_texture and not uses_gpu_stencil:
                bright, composite = (0, 0, 0), color
            else:
                bright, composite = glare_pixels(color, alpha, not uses_gpu_stencil or passes)
            for y in range(2, SIZE - 2):
                for x in range(2, SIZE - 2):
                    for frame, expected in ((2 * case, bright), (2 * case + 1, composite)):
                        actual = rgb_at(frames[frame], x, y)
                        assert max(abs(value - want) for value, want in zip(actual, expected)) <= 1, (
                            device, vertex_program, depth_texture, uses_gpu_stencil, case,
                            stencil, frame, x, y, actual, expected,
                        )


@pytest.mark.parametrize("vertex_program", [False, True])
def test_traced_glare_cpu_does_not_observe_stencil_clear(vertex_program, tmp_path):
    vertex = "-vsh" if vertex_program else ""
    frames, result = render_frames(f"cpu-glare{vertex}", tmp_path / "cpu.raw", 18)
    assert "glare threshold frames 18" in result.stdout
    for case, (color, alpha, _, _) in enumerate(GLARE_CASES):
        bright, composite = glare_pixels(color, alpha, True)
        for frame, expected in ((2 * case, bright), (2 * case + 1, composite)):
            for x, y in ((10, 15), (30, 32), (50, 45)):
                actual = rgb_at(frames[frame], x, y)
                assert max(abs(value - want) for value, want in zip(actual, expected)) <= 2, (
                    vertex_program, case, frame, x, y, actual, expected,
                )


def test_invalid_stencil_alias_option_is_rejected(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-stencil-invalid", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_STENCIL_ALIAS must be 0 or 1" in result.stderr


def test_invalid_direct_presentation_option_is_rejected(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-direct-invalid", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_DIRECT_PRESENT must be 0 or 1" in result.stderr


def test_invalid_render_scale_is_rejected(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-scale-invalid", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_SCALE must be native or a number from 0.5 to 10" in result.stderr


def test_invalid_native_output_scale_is_rejected(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-scale-output-invalid", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "RECOMP_GPU_OUTPUT produces a native scale outside" in result.stderr


@pytest.mark.parametrize("mode", [
    "scale-api-config", "scale-api-stale", "scale-init-retry-preflight",
    "scale-init-retry-vertex", "scale-init-retry-pixel", "scale-init-retry-sampler",
    "scale-init-retry-buffer", "scale-init-retry-fsr1-pixel", "scale-init-retry-fsr1-buffer",
])
def test_scale_configuration_is_transactional(tmp_path, mode):
    options = {"RECOMP_GPU_UPSCALE": "fsr1"} if "fsr1" in mode else {}
    result = render_compatibility_fixture(mode, tmp_path / "unused.raw", **options)
    assert result.returncode == 0, result.stderr
    if mode.startswith("scale-init-retry-"):
        assert "configuration not committed" in result.stderr
        assert "scale initialization retried" in result.stdout
    if "fsr1" in mode:
        assert "FSR 1 resources failed" in result.stderr
        assert "FSR 1 EASU/RCAS shaders ready" in result.stderr


def test_scale_ratio_divides_native_scale(tmp_path):
    result = render_compatibility_fixture("scale-api-ratio", tmp_path / "unused.raw")
    assert result.returncode == 0, result.stderr
    assert "scale ratio verified" in result.stdout
    assert "RECOMP_GPU_SCALE_RATIO must be 1, 1.3, 1.5, 1.7 or 2" in result.stderr
    assert "RECOMP_GPU_SCALE_RATIO is only valid with RECOMP_GPU_SCALE=native" in result.stderr
    assert "rendering at 1/1.7 of the output picture per axis" in result.stderr


def test_scale_steps_follow_the_gate(tmp_path):
    result = render_compatibility_fixture(
        "scale-api-steps", tmp_path / "unused.raw",
        RECOMP_GPU_SCALE_STEP_GATE=str(tmp_path / "steps.gate"))
    assert result.returncode == 0, result.stderr
    assert "scale steps verified" in result.stdout
    assert "RECOMP_GPU_SCALE_STEPS must be 2 to 8 ratios from 0.5 to 4" in result.stderr
    assert "RECOMP_GPU_SCALE_STEPS is only valid with RECOMP_GPU_SCALE=native" in result.stderr
    assert "RECOMP_GPU_SCALE_STEP_FLIPS must be a number of flips from 1 to 100000" in result.stderr
    assert "the steps run while that file exists" in result.stderr
    assert "are only valid with RECOMP_GPU_SCALE_STEPS" in result.stderr
    assert "steps ended after 9 flips; back to 1/1.5" in result.stderr


def test_scale_requests_apply_at_the_next_output_update(tmp_path):
    result = render_compatibility_fixture("scale-api-request", tmp_path / "unused.raw")
    assert result.returncode == 0, result.stderr
    assert "scale requests verified" in result.stdout
    assert "the new render size could not be used; staying at scale 4.500" in result.stderr


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
def test_scale_and_upscaling_change_while_presenting(tmp_path):
    result = render_compatibility_fixture(
        "gpu-hardware-scale-request-window", tmp_path / "unused.raw", RECOMP_GPU_SCALE="2")
    assert result.returncode == 0, result.stderr + result.stdout
    assert "scale request window verified" in result.stdout
    assert "FSR 1 EASU/RCAS shaders ready" in result.stderr
    assert "not committed" not in result.stderr


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
def test_frame_limit_shows_one_new_frame_every_refresh(tmp_path):
    result = render_compatibility_fixture(
        "gpu-hardware-frame-limit-window", tmp_path / "unused.raw",
        RECOMP_GPU_FRAME_LIMIT="refresh")
    assert result.returncode == 0, result.stderr + result.stdout
    if "refresh rate is not known" in result.stdout:
        pytest.skip(result.stdout.strip())
    assert "frame limit window verified" in result.stdout


def test_upscale_mip_bias_and_fsr1_range(tmp_path):
    result = render_compatibility_fixture("scale-api-mip-bias", tmp_path / "unused.raw")
    assert result.returncode == 0, result.stderr
    assert "upscaling mip bias verified" in result.stdout
    assert result.stderr.count("FSR 1 is enlarging") == 2
    assert "enlarging 640x480 to 1920x1440, 3.00x per axis" in result.stderr
    assert "enlarging 960x720 to 2880x2160, 3.00x per axis" in result.stderr


def test_upscale_options_are_parsed_strictly(tmp_path):
    result = render_compatibility_fixture("scale-api-upscale", tmp_path / "unused.raw")
    assert result.returncode == 0, result.stderr
    assert "upscale options verified" in result.stdout


@pytest.mark.parametrize(("options", "diagnostic"), [
    ({"RECOMP_GPU_UPSCALE": "bicubic"}, "RECOMP_GPU_UPSCALE must be catmull or fsr1"),
    ({"RECOMP_GPU_UPSCALE": "fsr1", "RECOMP_GPU_FSR_SHARPNESS": "2.5"},
     "RECOMP_GPU_FSR_SHARPNESS must be a number of stops from 0 (sharpest) to 2"),
    ({"RECOMP_GPU_UPSCALE_MIP_BIAS": "0.5"},
     "RECOMP_GPU_UPSCALE_MIP_BIAS must be auto or a number from -4 to 0"),
    ({"RECOMP_GPU_SCALE_RATIO": "1.5"},
     "RECOMP_GPU_SCALE_RATIO is only valid with RECOMP_GPU_SCALE=native"),
    ({"RECOMP_GPU_FRAME_LIMIT": "1"}, "RECOMP_GPU_FRAME_LIMIT must be 0 or refresh"),
])
def test_invalid_upscale_options_are_rejected_at_startup(tmp_path, options, diagnostic):
    result = render_compatibility_fixture("gpu-scale2", tmp_path / "unused.raw", **options)
    assert result.returncode != 0
    assert diagnostic in result.stderr


def test_fsr1_without_render_scale_is_reported_inactive(tmp_path):
    result = render_compatibility_fixture(
        "gpu", tmp_path / "gpu.raw", RECOMP_GPU_UPSCALE="fsr1"
    )
    assert result.returncode == 0, result.stderr
    assert "FSR 1 upscaling selected (RCAS sharpness 0.20 stops) but inactive" in result.stderr
    assert "EASU/RCAS shaders ready" not in result.stderr


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_fsr1_upscale_keeps_flat_colour_and_range(tmp_path, device):
    result = render_compatibility_fixture(
        f"gpu-{device}-scale2-fsr1-pixels", tmp_path / "unused.raw", RECOMP_GPU_UPSCALE="fsr1"
    )
    assert result.returncode == 0, result.stderr + result.stdout
    assert "FSR 1 upscaling selected (RCAS sharpness 0.20 stops); used where" in result.stderr
    assert "FSR 1 pixels verified" in result.stdout


@pytest.mark.parametrize("stage", [
    "shared-texture", "shared-rtv", "shared-handle", "shared-mutex",
    "color-second", "color-rtv", "color-srv", "migration-second",
    "depth-texture", "depth-view", "readback-texture", "readback-rtv",
    "staging-texture", "busy", "fsr-texture", "fsr-rtv", "fsr-srv",
])
@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_native_resize_retains_every_resource_on_failure_and_retries(tmp_path, stage, device):
    # The FSR 1 intermediate is allocated with the shared frame, so its
    # failures roll back the same transaction.
    options = {"RECOMP_GPU_UPSCALE": "fsr1"} if stage.startswith("fsr-") else {}
    result = render_compatibility_fixture(
        f"gpu-{device}-scale-txn-{stage}", tmp_path / "unused.raw", **options
    )
    assert result.returncode == 0, result.stderr
    assert "not committed; retaining scale 1.000, epoch 1 and prior resources" in result.stderr
    if stage == "busy":
        assert "shared frame resize deferred: prior frame is pending or busy" in result.stderr
    assert "scale transaction rolled back and retried" in result.stdout


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_native_output_only_and_rounded_size_changes(tmp_path, device):
    result = render_compatibility_fixture(
        f"gpu-{device}-scale-small", tmp_path / "unused.raw"
    )
    assert result.returncode == 0, result.stderr
    assert "small native changes verified" in result.stdout


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_scale_steps_keep_colours_and_roll_back(tmp_path, device):
    result = render_compatibility_fixture(
        f"gpu-{device}-scale-steps", tmp_path / "unused.raw", RECOMP_GPU_SCALE="native",
        RECOMP_GPU_SCALE_STEPS="1,0.5,2", RECOMP_GPU_SCALE_STEP_FLIPS="1",
        RECOMP_GPU_SCALE_STEP_GATE=str(tmp_path / "steps.gate"))
    assert result.returncode == 0, result.stderr
    assert "scale step resources verified" in result.stdout
    assert "output picture 640x480 not committed; retaining scale 1.000" in result.stderr


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
def test_scale_steps_are_marked_in_the_gpu_times(tmp_path):
    path = tmp_path / "gpu.csv"
    result = render_compatibility_fixture(
        "gpu-hardware-scale-steps-window", tmp_path / "unused.raw", RECOMP_GPU_SCALE="native",
        RECOMP_GPU_SCALE_STEPS="1,2,0.8", RECOMP_GPU_SCALE_STEP_FLIPS="10",
        RECOMP_GPU_SCALE_STEP_GATE=str(tmp_path / "steps.gate"), RECOMP_GPU_FRAME_TIME=str(path),
        RECOMP_GPU_FRAME_TIME_MS="0")
    assert result.returncode == 0, result.stderr + result.stdout
    assert "scale step window verified" in result.stdout
    rows = read_frame_time(path)
    # A flip draws the next frame at the new size, so each row names the size
    # its own frame was drawn at: 1200 lines, then 600, then 1500.
    round_ = [2.5] * 10 + [1.25] * 10 + [3.125] * 10
    assert [row[7] for row in rows][1:] == ([2.5] * 6 + round_ * 2 + [2.5] * 9)[1:]
    time = {scale: 0.0 for scale in (1.25, 2.5, 3.125)}
    for before, row in zip(rows[3:], rows[6:]):     # the counters trail by about a frame
        if before[7] == row[7]:
            time[row[7]] += row[2]
    assert time[3.125] > 2 * time[1.25] > 0         # 6.25 times the pixels


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
def test_a_new_render_size_starts_a_new_gpu_time_row(tmp_path):
    path = tmp_path / "gpu.csv"
    result = render_compatibility_fixture(
        "gpu-hardware-scale-steps-window", tmp_path / "unused.raw", RECOMP_GPU_SCALE="native",
        RECOMP_GPU_SCALE_STEPS="1,2,0.8", RECOMP_GPU_SCALE_STEP_FLIPS="10",
        RECOMP_GPU_SCALE_STEP_GATE=str(tmp_path / "steps.gate"), RECOMP_GPU_FRAME_TIME=str(path),
        RECOMP_GPU_FRAME_TIME_MS="1000")
    assert result.returncode == 0, result.stderr + result.stdout
    # The size changes long before a row is due. The nine flips after the last
    # change have no row.
    rows = read_frame_time(path, every_flip=False)
    assert [(row[0], row[7]) for row in rows][-5:] == [
        (26, 1.25), (36, 3.125), (46, 2.5), (56, 1.25), (66, 3.125)]
    assert all(row[7] == 2.5 or index == 0 for index, row in enumerate(rows[:-5]))


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
@pytest.mark.parametrize("upscale", ["catmull", "fsr1"])
def test_native_resize_tracks_the_live_letterboxed_presenter(tmp_path, upscale):
    result = render_compatibility_fixture(
        "gpu-hardware-scale-window", tmp_path / "unused.raw", RECOMP_GPU_UPSCALE=upscale
    )
    assert result.returncode == 0, result.stderr
    assert "final scaled presentation resolve failed" not in result.stderr
    assert "live native window resize verified" in result.stdout
    assert "output picture 600x450 not committed" in result.stderr
    assert "shared frame resize deferred: prior frame is pending or busy" in result.stderr


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
@pytest.mark.parametrize(("options", "windows", "biases", "outside"), [
    # 1200 lines at half size, then 900 lines held at the console's 480.
    ({"RECOMP_GPU_SCALE": "native", "RECOMP_GPU_SCALE_RATIO": "2"},
     ["scale 1.2500 color 800", "scale 1.0000 color 640"],
     ["-1.000: render scale 1.250 for a 1200-line", "-0.906: render scale 1.000 for a 900-line"],
     False),
    # A fixed preset below the window is enlarged, and biased, by its own ratio.
    ({"RECOMP_GPU_SCALE": "1.5"},
     ["scale 1.5000 color 960", "scale 1.5000 color 960"],
     ["-0.738: render scale 1.500 for a 1200-line", "-0.320: render scale 1.500 for a 900-line"],
     False),
    # 288 lines are outside FSR 1's range at 1200 lines, and at 900.
    ({"RECOMP_GPU_SCALE": "0.6"}, ["scale 0.6000 color 384", "scale 0.6000 color 384"],
     ["-2.059: render scale 0.600 for a 1200-line", "-1.645: render scale 0.600 for a 900-line"],
     True),
    # Native alone is not enlarged.
    ({"RECOMP_GPU_SCALE": "native"}, ["scale 2.5000 color 1600", "scale 1.8750 color 1200"],
     [], False),
])
def test_ratio_and_bias_follow_the_live_window(tmp_path, options, windows, biases, outside):
    result = render_compatibility_fixture(
        "gpu-hardware-scale-ratio-window", tmp_path / "unused.raw", RECOMP_GPU_UPSCALE="fsr1",
        RECOMP_GPU_MIPS="1", RECOMP_GPU_UPSCALE_MIP_BIAS="auto", **options,
    )
    assert result.returncode == 0, result.stderr
    assert "ratio window verified" in result.stdout
    assert "final scaled presentation resolve failed" not in result.stderr
    for i, (window, shared) in enumerate(zip(windows, ("1600x1200", "1200x900"))):
        assert f"ratio window {i}: {window} shared {shared}" in result.stdout, result.stdout
    lines = [line for line in result.stderr.splitlines() if "upscaling LOD bias -" in line]
    assert len(lines) == len(biases), lines
    for line, bias in zip(lines, biases):
        assert bias in line
    assert result.stderr.count("FSR 1 is enlarging") == int(outside)


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
@pytest.mark.parametrize(("stage", "upscale", "diagnostic"), [
    ("shared-resolve", "catmull", None),
    ("shared-resolve", "fsr1", None),
    ("fsr1-easu-constants", "fsr1", "mapping resolve constants failed 0x8007000E"),
    ("fsr1-rcas-constants", "fsr1", "mapping resolve constants failed 0x8007000E"),
])
def test_failed_upscaled_publish_falls_back_to_cpu_presentation(
        tmp_path, stage, upscale, diagnostic):
    # The fsr1-* stages fail inside the FSR pass: before EASU, and between
    # EASU and RCAS with the intermediate half written. Hardware only: the
    # live presenter cannot open a WARP device's shared frame.
    result = render_compatibility_fixture(
        f"gpu-hardware-scale-publish-{stage}", tmp_path / "unused.raw",
        RECOMP_GPU_UPSCALE=upscale,
    )
    assert result.returncode == 0, result.stderr + result.stdout
    assert ("final scaled presentation resolve failed; retaining CPU presentation"
            in result.stderr)
    assert result.stderr.count("final scaled presentation resolve failed") == 1
    if diagnostic:
        assert diagnostic in result.stderr
    assert "scaled publish failure verified" in result.stdout


def read_bmp24(path):
    """Width, height and bottom-up rows of (B, G, R) tuples from a 24-bit BMP."""
    data = path.read_bytes()
    assert data[:2] == b"BM"
    offset, width, height = (int.from_bytes(data[10:14], "little"),
                             int.from_bytes(data[18:22], "little", signed=True),
                             int.from_bytes(data[22:26], "little", signed=True))
    assert int.from_bytes(data[28:30], "little") == 24 and width > 0 and height > 0
    stride = (width * 3 + 3) & ~3
    assert len(data) == offset + stride * height
    rows = [[tuple(data[offset + y * stride + x * 3: offset + y * stride + x * 3 + 3])
             for x in range(width)] for y in range(height)]
    return width, height, rows


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
@pytest.mark.parametrize("upscale", ["catmull", "fsr1"])
def test_upscale_timing_and_matched_capture(tmp_path, upscale):
    captures = tmp_path / "captures"
    captures.mkdir()
    result = render_compatibility_fixture(
        "gpu-hardware-scale-diag", tmp_path / "unused.raw", RECOMP_GPU_UPSCALE=upscale,
        RECOMP_GPU_UPSCALE_TIMING="1", RECOMP_GPU_UPSCALE_CAPTURE=str(captures),
        RECOMP_GPU_UPSCALE_CAPTURE_EVERY="2", RECOMP_GPU_UPSCALE_CAPTURE_MAX="2",
    )
    assert result.returncode == 0, result.stderr + result.stdout
    assert "upscale diagnostics verified" in result.stdout
    assert f"presented resolve GPU time: {upscale} 80x80->800x600 n=5" in result.stderr
    assert "upscale capture limit 2 reached" in result.stderr
    index = (captures / "index.csv").read_text().splitlines()
    assert index[0].startswith("capture,frame_id,")
    assert len(index) == 3
    for line in index[1:]:
        fields = line.split(",")
        assert fields[2:7] == ["80", "80", "800", "600", upscale]
        assert float(fields[8]) > 0 and float(fields[9]) > 0
    for number in (1, 2):
        (source,) = captures.glob(f"up{number:04d}-f*-source.bmp")
        stem = source.name[:-len("source.bmp")]
        width, height, rows = read_bmp24(source)
        assert (width, height) == (80, 80)
        assert rows[40][0] == (255, 255, 255) and rows[40][79] == (0, 0, 0)
        outputs = []
        for name in ("catmull", "fsr1"):
            width, height, rows = read_bmp24(captures / f"{stem}{name}.bmp")
            assert (width, height) == (800, 600)
            # Far from the edge both filters keep the flat halves.
            assert all(abs(c - 255) <= 2 for c in rows[300][100])
            assert all(c <= 2 for c in rows[300][700])
            outputs.append(rows[300])
        # The two filters treat the edge differently.
        assert outputs[0] != outputs[1]


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
@pytest.mark.parametrize("gated", [False, True])
def test_upscale_capture_compares_the_mip_bias(tmp_path, gated):
    captures = tmp_path / "captures"
    captures.mkdir()
    # Open for two publishes, the gate still lets the started comparison finish.
    gate = {"RECOMP_GPU_UPSCALE_CAPTURE_GATE": str(tmp_path / "gate"),
            "RECOMP_GPU_UPSCALE_CAPTURE_EVERY": "1"} if gated else {
            "RECOMP_GPU_UPSCALE_CAPTURE_EVERY": "3"}
    result = render_compatibility_fixture(
        "gpu-hardware-scale-diag-bias", tmp_path / "unused.raw", RECOMP_GPU_UPSCALE="fsr1",
        RECOMP_GPU_SCALE="native", RECOMP_GPU_SCALE_RATIO="2", RECOMP_GPU_MIPS="1",
        RECOMP_GPU_UPSCALE_MIP_BIAS="-1", RECOMP_GPU_UPSCALE_CAPTURE=str(captures),
        RECOMP_GPU_UPSCALE_CAPTURE_BIAS="2", RECOMP_GPU_UPSCALE_CAPTURE_MAX="6", **gate,
    )
    assert result.returncode == 0, result.stderr + result.stdout
    assert "bias comparison verified" in result.stdout
    assert "each capture point is 2 frames with the upscaling mip bias, then 2" in result.stderr
    with_bias, without = "00FF00", "0000FF"
    # The picture's size is first known at the first flip, so that frame has no
    # bias; a change made at a flip then shows one frame later.
    frames = re.search(r"bias comparison frames:(.*)", result.stdout).group(1).split()
    assert frames == [without] + [with_bias] * 4 + [without] * 4 + [with_bias] * 7
    rows = [line.split(",") for line in (captures / "index.csv").read_text().splitlines()]
    assert rows[0][-1] == "mip_bias"
    assert [row[-1] for row in rows[1:]] == (
        ["-1.000"] * 2 + ["0.000"] * 2 + ([] if gated else ["-1.000"] * 2))
    for row in rows[1:]:
        (source,) = captures.glob(f"up{int(row[0]):04d}-f*-source.bmp")
        width, height, pixels = read_bmp24(source)
        assert (width, height) == (64, 64)
        # Bottom-up rows of (B, G, R).
        assert pixels[60][4] == ((0, 255, 0) if row[-1] == "-1.000" else (255, 0, 0))


def read_frame_time(path, every_flip=True):
    lines = path.read_text().splitlines()
    assert lines[0] == "flip,t_us,gpu_us,other_engines_us,other_programs_us,wait_us,clock_mhz,scale"
    rows = [[float(field) if field else None for field in line.split(",")]
            for line in lines[1:]]
    if every_flip:
        assert [row[0] for row in rows] == list(range(1, len(rows) + 1))
    assert all(b[0] > a[0] for a, b in zip(rows, rows[1:]))
    assert all(b[1] > a[1] for a, b in zip(rows, rows[1:]))
    return rows


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_gpu_frame_time_follows_the_work_and_leaves_out_idle_gaps(tmp_path, device):
    heavy = {}
    scales = ("1", "4") if device == "hardware" else ("2",)
    for scale in scales:
        path = tmp_path / f"gpu-{scale}.csv"
        result = render_compatibility_fixture(
            f"gpu-{device}-frame-time", tmp_path / "unused.raw", RECOMP_GPU_SCALE=scale,
            RECOMP_GPU_FRAME_TIME=str(path), RECOMP_GPU_FRAME_TIME_MS="0")
        assert result.returncode == 0, result.stderr + result.stdout
        assert "[GPU-TIME] measuring GPU time per flip" in result.stderr
        rows = read_frame_time(path)
        assert len(rows) == 80
        assert all(row[7] == float(scale) for row in rows)
        # The counters trail by about a frame, so leave out the first rows of each half.
        busy, light = rows[5:40], rows[45:]
        elapsed = busy[-1][1] - rows[4][1]
        heavy[scale] = sum(row[2] for row in busy)
        if scale == scales[-1]:
            # Medians: WARP draws on the CPU, where other work can stretch a frame.
            assert statistics.median(row[2] for row in busy) > 3 * statistics.median(
                row[2] for row in light)
            # The CPU waits at each flip for the GPU to finish the frame.
            assert sum(row[5] for row in busy) > heavy[scale] / 4
        # Each frame ends with 8 ms or more in which the GPU has nothing to do.
        assert 0 < heavy[scale] < elapsed - 8000 * len(busy)
        assert device == "warp" or max(row[6] for row in rows) > 0
    if device == "hardware":        # 16 times the pixels
        assert heavy["4"] > 3 * heavy["1"]


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
def test_gpu_frame_time_shows_the_work_of_other_programs(tmp_path):
    def run(name):
        return render_compatibility_fixture(
            "gpu-hardware-frame-time", tmp_path / "unused.raw", RECOMP_GPU_SCALE="4",
            RECOMP_GPU_FRAME_TIME=str(tmp_path / name), RECOMP_GPU_FRAME_TIME_MS="0")

    with ThreadPoolExecutor(2) as pool:
        for result in pool.map(run, ("a.csv", "b.csv")):
            assert result.returncode == 0, result.stderr + result.stdout
    a, b = (read_frame_time(tmp_path / name) for name in ("a.csv", "b.csv"))
    start, end = max(a[4][1], b[4][1]), min(a[39][1], b[39][1])
    assert end - start > 100000, "the two fixtures draw at the same time"
    own = [sum(row[2] for row in rows if start < row[1] <= end) for rows in (a, b)]
    programs = [sum(row[4] for row in rows if start < row[1] <= end) for rows in (a, b)]
    # Each sees at least most of the other's work, whatever else is running.
    assert programs[0] > own[1] / 2 and programs[1] > own[0] / 2


@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_gpu_frame_time_reads_the_counters_every_tenth_of_a_second(tmp_path, device):
    path = tmp_path / "gpu.csv"
    result = render_compatibility_fixture(
        f"gpu-{device}-frame-time", tmp_path / "unused.raw", RECOMP_GPU_SCALE="2",
        RECOMP_GPU_FRAME_TIME=str(path))
    assert result.returncode == 0, result.stderr + result.stdout
    assert "at most one row per 100 ms" in result.stderr
    rows = read_frame_time(path, every_flip=False)
    # 80 flips of 8 ms or more: rows at least 100 ms apart, each covering several flips.
    assert 4 <= len(rows) < 80 and rows[-1][0] <= 80
    assert all(after[1] - before[1] >= 100000 for before, after in zip(rows, rows[1:]))
    if device == "hardware":        # WARP can take longer than 100 ms for a heavy frame
        assert all(after[0] - before[0] > 1 for before, after in zip(rows, rows[1:]))
        heavy = [row for row in rows if row[0] <= 40]
        light = [(before, row) for before, row in zip(rows, rows[1:]) if before[0] > 41]
        assert heavy and light
        assert (sum(row[2] for row in heavy) / heavy[-1][0] >
                3 * sum(row[2] for _, row in light) / (light[-1][1][0] - light[0][0][0]))
        assert sum(row[2] for row in rows) < rows[-1][1] - rows[0][1] + 200000


@pytest.mark.parametrize("value", ["-1", "1001", "10x", " 5", "often"])
def test_gpu_frame_time_interval_must_be_a_number_of_milliseconds(tmp_path, value):
    result = render_compatibility_fixture(
        "gpu-frame-time", tmp_path / "unused.raw",
        RECOMP_GPU_FRAME_TIME=str(tmp_path / "gpu.csv"), RECOMP_GPU_FRAME_TIME_MS=value)
    assert result.returncode != 0
    assert "RECOMP_GPU_FRAME_TIME_MS must be a whole number from 0" in result.stderr
    assert not (tmp_path / "gpu.csv").exists()


def test_gpu_frame_time_is_off_by_default_and_needs_a_writable_file(tmp_path):
    result = render_compatibility_fixture("gpu-frame-time", tmp_path / "unused.raw")
    assert result.returncode == 0, result.stderr
    assert "GPU-TIME" not in result.stderr
    result = render_compatibility_fixture(
        "gpu-frame-time", tmp_path / "unused.raw",
        RECOMP_GPU_FRAME_TIME=str(tmp_path / "missing" / "gpu.csv"))
    assert result.returncode != 0
    assert "[GPU-TIME] cannot create the RECOMP_GPU_FRAME_TIME file" in result.stderr


@pytest.mark.parametrize(("options", "diagnostic"), [
    ({"RECOMP_GPU_UPSCALE_CAPTURE_BIAS": "61"},
     "RECOMP_GPU_UPSCALE_CAPTURE_BIAS must be a whole number from 1 to 60"),
    ({"RECOMP_GPU_UPSCALE_TIMING": "2"}, "RECOMP_GPU_UPSCALE_TIMING must be 0 or 1"),
    ({"RECOMP_GPU_UPSCALE_CAPTURE": "Z:\\no\\such\\directory"},
     "RECOMP_GPU_UPSCALE_CAPTURE must name an existing directory"),
    ({"RECOMP_GPU_UPSCALE_CAPTURE_EVERY": "0"},
     "RECOMP_GPU_UPSCALE_CAPTURE_EVERY must be a whole number from 1 to 1000000"),
    ({"RECOMP_GPU_UPSCALE_CAPTURE_MAX": "-1"},
     "RECOMP_GPU_UPSCALE_CAPTURE_MAX must be a whole number from 1 to 1000"),
])
def test_invalid_upscale_diagnostics_are_rejected_at_startup(tmp_path, options, diagnostic):
    result = render_compatibility_fixture("gpu-scale2", tmp_path / "unused.raw", **options)
    assert result.returncode != 0
    assert diagnostic in result.stderr


@pytest.mark.skipif(
    not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device"
)
def test_native_resize_flip_fallback_prepares_readback_before_commit(tmp_path):
    result = render_compatibility_fixture(
        "gpu-hardware-scale-window-fallback", tmp_path / "unused.raw"
    )
    assert result.returncode == 0, result.stderr
    assert "readback texture creation failed" in result.stderr
    assert "output picture 640x480 not committed" in result.stderr
    assert "readback resolve creation failed" in result.stderr
    assert "output picture 800x600 not committed" in result.stderr
    assert "flip fallback transaction verified" in result.stdout


@pytest.mark.parametrize("query_mode", ["sync", "async"])
@pytest.mark.parametrize("device", [
    "warp",
    pytest.param("hardware", marks=pytest.mark.skipif(
        not HARDWARE, reason="set BRUTEFORCE_TEST_D3D11_HARDWARE=1 for a hardware device")),
])
def test_visibility_query_spanning_failed_and_successful_resize(tmp_path, query_mode, device):
    result = render_compatibility_fixture(
        f"gpu-{device}-scale-query-{query_mode}", tmp_path / "unused.raw"
    )
    assert result.returncode == 0, result.stderr
    assert "scale query count 48" in result.stdout
    assert "mixed-AA target query count 48" in result.stdout
    assert "not committed; retaining scale" in result.stderr


def test_scaled_rendering_rejects_disabled_shared_presentation(tmp_path):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), "gpu-scale2-direct-off", str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "scaled rendering requires shared GPU presentation" in result.stderr


@pytest.mark.parametrize("mode", [
    "gpu-scale2-depth",
    "gpu-scale2-stencil",
    "gpu-scale2-depth-stencil",
    "gpu-scale05-stencil",
    "gpu-scale-window-depth-stencil",
])
def test_scaled_depth_aliases_are_rejected_explicitly(tmp_path, mode):
    env = {key: value for key, value in os.environ.items() if not key.startswith("RECOMP_")}
    result = subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(tmp_path / "unused.raw")],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode != 0
    assert "scaled depth/stencil texture aliases are not supported" in result.stderr


@pytest.mark.parametrize("mode", ["guard", "guard-invalid"])
def test_surface_guard_page_exclusion(mode, tmp_path):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("RECOMP_") and not key.startswith("BRUTEFORCE_SURFACE_GUARD")}
    report = tmp_path / "guard.csv"
    result = subprocess.run(
        [D3D11_EXE, str(XBE), mode, str(report)],
        capture_output=True, text=True, check=False, timeout=30, env=env,
    )
    assert result.returncode == 0, result.stderr
    if mode == "guard-invalid":
        assert "BRUTEFORCE_SURFACE_GUARD_EXCLUDE_PAGE requires" in result.stderr
    else:
        assert "surface guard exclusion passed" in result.stdout
        contents = report.read_text()
        assert re.search(r"# EXCLUDED_PAGE,[0-9A-F]{8},4096: accesses on this page are not observed",
                         contents)
        assert re.search(r", [1-9]\d* faults,", contents), contents
        assert re.search(r",[^,\n]+\+0x[0-9a-f]+$", contents, re.MULTILINE), contents
