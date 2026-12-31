"""bench.py --scale-steps: render sizes compared within one still scene."""
from pathlib import Path
import sys

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bench  # noqa: E402
import bench_control  # noqa: E402


FULL = 3.0      # a 1440-line window
VARIANT = {"RECOMP_GPU": "d3d11", "RECOMP_GPU_SCALE": "native"}


class SimulatedGame:
    """A runtime at 100 flips/s that follows the step options in its environment.

    Its frame statistics reach the file 50 flips late. The GPU needs 1 ms per
    unit of scale squared and 0.5 ms for anything else.
    """
    returncode = None
    moves_after = None              # flips of the still scene before it changes
    lowest = 1.0
    other_programs = 0.0            # share of the GPU
    resizes_in_flip = False         # as Vulkan does: a step's last flip already shows the next size

    def __init__(self, env):
        self.env = env
        self.frames = Path(env["RECOMP_FRAME_STATS"])
        self.frames.write_text("flip,t_us,draws,program_vertices,hash,distinct,constants\n")
        assert env["RECOMP_GPU_FRAME_TIME_MS"] == "0", "the steps need a row for each flip"
        self.gpu = Path(env["RECOMP_GPU_FRAME_TIME"])
        self.gpu.write_text("flip,t_us,gpu_us,other_engines_us,other_programs_us,wait_us,"
                            "clock_mhz,scale\n")
        self.gate = Path(env["RECOMP_GPU_SCALE_STEP_GATE"])
        self.ratios = [float(text) for text in env["RECOMP_GPU_SCALE_STEPS"].split(",")]
        self.step_flips = int(env["RECOMP_GPU_SCALE_STEP_FLIPS"])
        self.flips = self.stepped = 0
        self.scale, self.hash = FULL, None
        self.pending = []

    def poll(self):
        return None

    def run(self, count):
        gpu = []
        for _ in range(count):
            self.flips += 1
            # The menus are over 80 s after the first flip.
            t = 1_000_000 + (0 if self.flips == 1 else 80_000_000) + self.flips * 10_000
            still = self.moves_after is None or self.flips < self.moves_after
            drawn, ratio = self.scale, 1.0
            if self.gate.exists():
                ratio = self.ratios[self.stepped // self.step_flips % len(self.ratios)]
                self.stepped += 1
            self.scale = max(FULL / ratio, self.lowest)
            shown = self.scale if self.resizes_in_flip else drawn
            picture = f"{int(shown * 1000) if still else 10_000 + self.flips:016x}"
            self.pending.append(f"{self.flips},{t},1600,130000,{picture},"
                                f"{int(picture != self.hash)},c\n")
            self.hash = picture
            gpu.append(f"{self.flips},{t + 1000},{500 + 1000 * drawn ** 2:.1f},1.0,"
                       f"{10_000 * self.other_programs:.1f},2000.0,2000,{drawn:.4f}\n")
        with self.gpu.open("a") as stream:
            stream.writelines(gpu)
        with self.frames.open("a") as stream:
            stream.writelines(self.pending[:-50])
        self.pending = self.pending[-50:]


@pytest.fixture
def game(monkeypatch, tmp_path):
    """Replaces the game and the clock; returns the simulated games started."""
    started = []
    clock = [0.0]

    def launch(_command, env, **_kwargs):
        started.append(SimulatedGame(env))
        return started[-1]

    def sleep(seconds):
        clock[0] += seconds
        started[-1].run(round(seconds * 100))

    def shutdown(process):
        process.run(50)
        return {"method": "ctrl_break", "forced": False, "exit_code": 0, "error": None}

    monkeypatch.setattr(bench.build, "prepare_game_run", lambda _config, **kwargs: (
        ["fixture"], tmp_path / "generation" / "boots" / "id", kwargs["base_env"]))
    monkeypatch.setattr(bench.subprocess, "Popen", launch)
    monkeypatch.setattr(bench_control, "shutdown_process", shutdown)
    monkeypatch.setattr(bench.time, "monotonic", lambda: clock[0])
    monkeypatch.setattr(bench.time, "sleep", sleep)
    for name, value in (("moves_after", None), ("lowest", 1.0), ("other_programs", 0.0),
                        ("resizes_in_flip", False)):
        monkeypatch.setattr(SimulatedGame, name, value)
    return started


def run(tmp_path, text="1,1.5,1.7,2", scene="stationary"):
    return bench.run_once(
        tmp_path / "run", "steps", scene, dict(VARIANT), 1, 900, False, False, "Release",
        scale_steps=bench.parse_scale_steps(text, bench.SCALE_STEP_FLIPS, bench.SCALE_STEP_ROUNDS))


def test_one_launch_compares_every_render_size(tmp_path, game, capsys):
    result = run(tmp_path)
    assert not result.get("error")
    steps = result["scale_steps"]
    assert [(size["ratio"], size["lines"]) for size in steps["sizes"]] == [
        (1.0, 1440), (1.5, 960), (1.7, 847), (2.0, 720)]
    assert steps["passes_per_size"] >= bench.SCALE_STEP_ROUNDS
    assert steps["scene_changed_after_flips"] is None and "warning" not in steps
    for size in steps["sizes"]:
        # 0.5 ms of the simulated GPU time does not depend on the size.
        assert size["gpu_ms_per_flip"] == pytest.approx(0.5 + size["scale"] ** 2, abs=0.002)
        assert size["flip_ms"] == 10.0 and size["draws_per_frame"] == 1600
        assert size["flips"] == steps["passes_per_size"] * (
            bench.SCALE_STEP_FLIPS - bench.SCALE_STEP_SETTLE - 1)
        assert len(size["gpu_ms_per_flip_passes"]) == steps["passes_per_size"]
    assert steps["reference_lines"] == 1440
    assert steps["sizes"][0]["gpu_time_vs_reference"] == 1.0
    assert steps["sizes"][3]["gpu_time_vs_reference"] == pytest.approx(2.75 / 9.5, abs=0.001)

    process, = game
    assert not process.gate.exists() and process.scale == FULL, "the steps end with the measurement"
    assert process.env["RECOMP_GPU_SCALE_STEPS"] == "1,1.5,1.7,2"
    assert result["options"]["scale_steps"]["flips"] == bench.SCALE_STEP_FLIPS
    # The still scene can end after about 360 flips.
    assert result["marks"]["steps_end"] - result["marks"]["hold"] < 380
    assert "stationary" not in result, "the hold is not measured at one size"
    table = bench.summarize([result])["steps"]
    assert table["gpu_ms_at_1440_lines"]["mean"] == 9.5 and table["gpu_ms_at_720_lines"]["n"] == 1
    bench.print_scale_steps(steps)
    printed = capsys.readouterr().out
    assert "720 lines: GPU   2.750 ms/flip (passes 2.750-2.750), 0.29; flip 10.00 ms" in printed


def test_sizes_above_the_output_are_compared_with_it(tmp_path, game):
    steps = run(tmp_path, "0.6667,1,2")["scale_steps"]
    assert [size["lines"] for size in steps["sizes"]] == [2160, 1440, 720]
    assert steps["reference_lines"] == 1440
    assert steps["sizes"][0]["gpu_time_vs_reference"] == pytest.approx(20.75 / 9.5, abs=0.001)


def test_play_follows_the_comparison_at_the_configured_size(tmp_path, game):
    result = run(tmp_path, scene="movement")
    assert not result.get("error")
    assert result["scale_steps"]["passes_per_size"] >= bench.SCALE_STEP_ROUNDS
    marks = result["marks"]
    assert marks["steps_end"] == marks["input_start"] < marks["movement_start"]
    assert result["movement"]["seconds"] == pytest.approx(bench.MOVEMENT_SECONDS, abs=0.5)
    # Every measured flip was drawn at the window's full size.
    assert result["movement_gpu"]["gpu_ms_per_flip"] == pytest.approx(9.5, abs=0.002)
    process, = game
    assert not process.gate.exists()
    sent = [event["input"] for event in result["input_events"] if event["kind"] == "script"]
    assert sent == [line for _, line in bench.MOVEMENT_INPUT]


def test_a_picture_redrawn_in_the_last_flip_of_a_step_is_no_new_scene(tmp_path, game, monkeypatch):
    monkeypatch.setattr(SimulatedGame, "resizes_in_flip", True)
    result = run(tmp_path)
    assert not result.get("error")
    steps = result["scale_steps"]
    assert steps["scene_changed_after_flips"] is None
    assert steps["passes_per_size"] >= bench.SCALE_STEP_ROUNDS
    assert steps["sizes"][0]["gpu_ms_per_flip"] == pytest.approx(9.5, abs=0.002)


def test_steps_after_the_scene_changes_are_left_out(tmp_path, game, monkeypatch):
    monkeypatch.setattr(SimulatedGame, "moves_after", 290)
    result = run(tmp_path)
    steps = result["scale_steps"]
    assert not result.get("error")
    assert steps["passes_per_size"] == 2
    assert 200 < steps["scene_changed_after_flips"] < 290
    assert steps["sizes"][0]["gpu_ms_per_flip"] == pytest.approx(9.5, abs=0.002)


def test_a_scene_that_changes_too_soon_is_an_error(tmp_path, game, monkeypatch):
    monkeypatch.setattr(SimulatedGame, "moves_after", 150)
    result = run(tmp_path)
    assert "too few render-size steps to compare" in result["error"]
    assert "the scene changed after" in result["error"]
    assert bench.summarize([result])["steps"]["runs"] == 0


def test_ratios_with_the_same_size_are_reported(tmp_path, game, monkeypatch):
    monkeypatch.setattr(SimulatedGame, "lowest", 1.8)
    steps = run(tmp_path)["scale_steps"]
    assert [size["lines"] for size in steps["sizes"]] == [1440, 960, 864]
    assert "4 ratios gave only 3 render sizes" in steps["warning"]
    assert all(size["ratio"] is None for size in steps["sizes"])


def test_other_programs_are_reported(tmp_path, game, monkeypatch):
    monkeypatch.setattr(SimulatedGame, "other_programs", 0.4)
    result = run(tmp_path)
    assert result["scale_steps"]["other_programs_busy_pct"] == 40.0
    assert "render sizes 40%" in bench.gpu_sharing_warning(result)


def test_a_renderer_without_steps_is_an_error(tmp_path, game, monkeypatch):
    monkeypatch.setattr(SimulatedGame, "lowest", FULL)
    result = run(tmp_path)
    assert "too few render-size steps to compare" in result["error"]


@pytest.mark.parametrize("text", ["1", "1,", "1,,2", "1, 2", "1,0.4", "1,5", "1,x", "1,1.0",
                                  "1,1.1,1.2,1.3,1.4,1.5,1.6,1.7,1.8"])
def test_invalid_ratios(text):
    with pytest.raises(bench.BenchError, match="--scale-steps must be 2 to 8 different ratios"):
        bench.parse_scale_steps(text, 20, 3)


@pytest.mark.parametrize(("arguments", "message"), [
    (["--variant", "a:RECOMP_GPU=d3d11,RECOMP_GPU_SCALE=4.5"], "RECOMP_GPU_SCALE=native"),
    (["--variant", "a:RECOMP_GPU_SCALE=native"], "RECOMP_GPU=d3d11 or vulkan"),
    (["--variant", "a:RECOMP_GPU=d3d11,RECOMP_GPU_SCALE=native,RECOMP_GPU_SCALE_STEPS=1"],
     "RECOMP_GPU_SCALE_STEPS is managed by the benchmark"),
    (["--scene", "movement", "--capture-movement"], "cannot be combined"),
    (["--scene", "movement", "--trace-frame"], "cannot be combined"),
    (["--capture"], "cannot be combined"),
    (["--scale-step-flips", "9"], "--scale-step-flips must be at least 10"),
    (["--scale-step-rounds", "1"], "--scale-step-rounds must be at least 2"),
])
def test_unusable_options_do_not_start_the_game(tmp_path, monkeypatch, capsys, arguments, message):
    monkeypatch.setattr(bench, "run_once", lambda *_args: pytest.fail("game was started"))
    variant = [] if "--variant" in arguments else [
        "--variant", "a:RECOMP_GPU=d3d11,RECOMP_GPU_SCALE=native"]
    assert bench.main(["--scale-steps", "1,2", "--out", str(tmp_path / "out"),
                       *variant, *arguments]) == 1
    assert message in capsys.readouterr().err
    assert not (tmp_path / "out").exists()


def test_the_command_line_prints_the_comparison(tmp_path, game, capsys):
    assert bench.main(["--scale-steps", "1,2", "--runs", "1", "--retries", "0", "--variant",
                       "steps:RECOMP_GPU=d3d11,RECOMP_GPU_SCALE=native",
                       "--out", str(tmp_path / "out")]) == 0
    printed = capsys.readouterr().out
    assert "render sizes on the same still scene" in printed
    assert "gpu_ms_at_720_lines" in printed
    assert len(game) == 1 and "BRUTEFORCE_PROFILE" not in game[0].env
