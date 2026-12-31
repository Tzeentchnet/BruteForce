"""bench.py --readiness screens: presses that follow the menu screens."""
from pathlib import Path
import sys

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bench  # noqa: E402
import bench_control  # noqa: E402


class SimulatedMenus:
    """The title's screens by draws per flip, as local runs recorded them."""

    def __init__(self, rate=60, lost=(), boot=22.0, stray=None):
        self.rate = rate                # flips per second
        self.lost = set(lost)           # numbers of the presses the title does not see
        self.boot = boot
        self.stray = stray              # (screen, button) pressed once by someone else
        self.name, self.since = "boot", 0.0
        self.flips = self.presses = 0
        self.answers = []               # (screen, press) of each press the title saw
        self.next = None                # (time, screen) after a transition

    @property
    def now(self):
        return self.flips / self.rate

    def go(self, name, delay=1.0):
        self.next = self.now + delay, name

    def press(self, button):
        self.presses += 1
        if self.presses in self.lost or self.next:
            return
        self.answers.append((self.name, button))
        if self.name in ("movie", "title") and button == "a":
            self.go("title" if self.name == "movie" else "main", 2.0)
        elif self.name == "main":
            self.go({"a": "campaign", "down": "other", "b": "title"}[button], 0.2)
        elif self.name == "other":
            self.go({"a": "deeper", "down": "other", "b": "title"}[button], 0.2)
        elif self.name == "deeper" and button == "b":
            self.go("other", 0.2)
        elif self.name == "campaign":
            self.go({"a": "story", "down": "quick", "b": "main"}[button], 0.2)
        elif self.name == "quick" and button == "a":
            self.go("cards")
        elif self.name == "intro" and button == "a":
            self.go("world")

    def flip(self):
        """Draws and picture of the next flip."""
        self.flips += 1
        if self.next and self.now >= self.next[0]:
            self.name, self.since, self.next = self.next[1], self.now, None
        seconds = self.now - self.since
        ends = {"boot": (self.boot, "movie"), "cards": (4.0, "intro"),
                "title": (50.0, "movie")}.get(self.name)
        if ends and seconds >= ends[0] and not self.next:
            self.name, self.since, seconds = ends[1], self.now, 0.0
        moving = f"{self.name}{self.flips}"
        if self.stray and self.name == self.stray[0] and seconds > 0.3:
            button, self.stray = self.stray[1], None
            self.press(button)
        if self.name == "campaign":     # its entries move in over 1.6 s
            return 437 + min(12, int(seconds * 7.5)), moving
        if self.name == "deeper":
            return min(385, 371 + int(seconds * 10)), moving
        if self.name == "cards":        # single empty flips between the cards
            return (0 if self.flips % 50 == 0 else 18 if seconds < 3 else 36), moving
        if self.name == "world":
            if seconds < 2:             # a still briefing, then the opening
                return 428, "briefing"
            if seconds < 12:
                return 392 + self.flips % 500, moving
            return 1600, "hold"
        return {"title": 145, "main": 421, "other": 299, "quick": 333,
                "story": 149}.get(self.name, 0), moving


def follow(menus, seconds=200):
    route, presses = bench.MenuRoute(), []
    while menus.now < seconds:
        draws, _ = menus.flip()
        press = route.step({"t": 1000 + menus.now, "draws": draws})
        if press == "world":
            return presses
        if press:
            presses.append((round(menus.now, 1), press))
            menus.press(press.split(":")[0])
    pytest.fail(f"no world on {menus.name}: {presses}")


@pytest.mark.parametrize("rate", [6, 13, 60, 143])
def test_the_tutorial_is_reached_at_any_speed(rate):
    menus = SimulatedMenus(rate)
    presses = follow(menus)
    assert menus.name == "world"
    assert presses[0][0] >= bench.FIRST_PRESS_SECONDS
    answered = [item for item in menus.answers if item[0] in ("title", "main", "campaign", "quick")]
    assert answered == [("title", "a"), ("main", "a"), ("campaign", "down"), ("quick", "a")]


@pytest.mark.parametrize("lost", range(1, 8))
def test_a_lost_press_is_repeated(lost):
    menus = SimulatedMenus(lost=[lost])
    follow(menus)
    assert menus.name == "world"


def test_the_wrong_menu_is_left_again():
    menus = SimulatedMenus(stray=("main", "down"))
    follow(menus)
    assert ("other", "b") in menus.answers and menus.name == "world"


def test_an_unknown_screen_is_an_error():
    route = bench.MenuRoute()
    with pytest.raises(bench.BenchError, match="unrecognised menu screen with 232 draws"):
        for flip in range(2000):
            route.step({"t": flip / 10, "draws": 232})


def test_a_slow_start_is_waited_for():
    assert follow(SimulatedMenus(boot=70.0))


class SimulatedProcess:
    """Writes frame statistics and reads the live presses the benchmark appends."""
    returncode = None

    def __init__(self, env):
        self.env, self.menus, self.read, self.hash = env, SimulatedMenus(), 0, None
        self.frames = Path(env["RECOMP_FRAME_STATS"])
        self.frames.write_text("flip,t_us,draws,program_vertices,hash,distinct,constants\n")

    def poll(self):
        return None

    def run(self, seconds):
        lines = Path(self.env["RECOMP_PAD_LIVE"]).read_text().splitlines()
        for line in lines[self.read:]:
            self.menus.press(line.split(":")[0])
        self.read = len(lines)
        with self.frames.open("a") as stream:
            for _ in range(round(seconds * self.menus.rate)):
                draws, picture = self.menus.flip()
                stream.write(f"{self.menus.flips},{1_000_000 + int(self.menus.now * 1e6)},{draws},"
                             f"1,{picture},{int(picture != self.hash)},c\n")
                self.hash = picture


def test_the_still_scene_is_measured_after_the_menus(tmp_path, monkeypatch):
    started, clock = [], [0.0]

    def launch(_command, env, **_kwargs):
        started.append(SimulatedProcess(env))
        return started[-1]

    def sleep(seconds):
        clock[0] += seconds
        started[-1].run(seconds)

    monkeypatch.setattr(bench.build, "prepare_game_run", lambda _config, **kwargs: (
        ["fixture"], tmp_path / "generation" / "boots" / "id", kwargs["base_env"]))
    monkeypatch.setattr(bench.subprocess, "Popen", launch)
    monkeypatch.setattr(bench_control, "shutdown_process", lambda _process: {
        "method": "ctrl_break", "forced": False, "exit_code": 0, "error": None})
    monkeypatch.setattr(bench.time, "monotonic", lambda: clock[0])
    monkeypatch.setattr(bench.time, "sleep", sleep)
    result = bench.run_once(tmp_path / "run", "cpu", "stationary", {}, 1, 900, False, False,
                            "Release", readiness="screens")
    assert not result.get("error") and result["stationary"]["complete"]
    # Not the briefing, which is still too.
    assert result["stationary"]["draws_per_frame"] == 1600
    process, = started
    assert "RECOMP_PAD_SCRIPT" not in process.env
    assert all(screen != "world" for screen, _ in process.menus.answers)
    assert [event["input"] for event in result["menu_events"]].count("down:200") == 1
    assert {event["draws"] for event in result["menu_events"]} >= {145, 421, 449, 333}
    assert result["readiness"]["mode"] == "screens"
