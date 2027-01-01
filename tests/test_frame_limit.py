import os
import re
import subprocess

import pytest


EXE = os.environ.get("BRUTEFORCE_TEST_FRAME_LIMIT")

pytestmark = pytest.mark.skipif(
    not EXE, reason="Set BRUTEFORCE_TEST_FRAME_LIMIT to the built frame limit test")


def run(*arguments):
    return subprocess.run([EXE, *arguments], capture_output=True, text=True, timeout=30)


def test_the_rule_gives_every_refresh_one_new_frame():
    result = run("rule")
    assert result.returncode == 0, result.stderr


def test_the_limit_follows_the_screens_refresh_rate():
    # Another program can take the CPU for a moment.
    for _ in range(4):
        result = run("real", "0.4")
        if result.returncode == 77:
            pytest.skip(result.stdout.strip())
        assert result.returncode == 0, result.stderr
        rate = re.search(r"screen ([\d.]+) Hz", result.stdout)[1]
        # One line for one rate, although it is looked up every second.
        assert result.stderr == f"[GPU] frame rate limited to the screen's {rate} Hz\n"
        took = {float(work): float(frame) for work, frame in re.findall(
            r"work ([\d.]+) refreshes: a frame took ([\d.]+)", result.stdout)}
        assert list(took) == [0.0, 0.3, 0.7, 1.3, 2.4]
        assert all(frame > 0.97 and frame >= work for work, frame in took.items())
        # Faster frames are held to the screen's rate, and longer ones not at all.
        if all(frame < max(1.0, work) * 1.02 for work, frame in took.items()):
            return
    pytest.fail(result.stdout)
