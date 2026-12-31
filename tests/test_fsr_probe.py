import hashlib
import os
from pathlib import Path
import shutil
import subprocess

import pytest


PROBE = os.environ.get("BRUTEFORCE_TEST_FSR_PROBE")
FAKE = os.environ.get("BRUTEFORCE_TEST_FSR_FAKE")
# AMD's own library is not part of the project; name a local copy to test with it.
LIBRARY = os.environ.get("BRUTEFORCE_TEST_FSR_LIBRARY")
NAME = "amd_fidelityfx_upscaler_vk.dll"
pytestmark = pytest.mark.skipif(
    not PROBE or not FAKE, reason="Set BRUTEFORCE_TEST_FSR_PROBE and BRUTEFORCE_TEST_FSR_FAKE")


def probe(*args, fake=None, cwd=None):
    env = {name: value for name, value in os.environ.items() if name != "FSR_FAKE"}
    if fake:
        env["FSR_FAKE"] = fake
    result = subprocess.run([PROBE, *map(str, args)], capture_output=True, text=True,
                            encoding="utf-8", errors="replace", timeout=120, env=env, cwd=cwd)
    if result.returncode == 4:
        pytest.skip("Vulkan is not available")
    return result


def test_a_missing_library_is_named_in_the_window_and_the_report(tmp_path):
    report = tmp_path / "report.txt"
    result = probe("--library", tmp_path, "--report", report)
    assert result.returncode == 3
    assert result.stdout == f"AMD's FSR library, {NAME}, was not found.\n"
    assert report.read_text() == result.stdout


def test_an_unknown_file_is_not_loaded(tmp_path):
    folder = tmp_path / "Konsole ä"
    folder.mkdir()
    shutil.copy(FAKE, folder / NAME)
    result = probe("--library", folder, "--list")
    assert result.returncode == 3
    assert "was not loaded" in result.stdout and "FSR 4.1.2" in result.stdout
    assert hashlib.sha256(Path(FAKE).read_bytes()).hexdigest() in result.stdout


def test_a_file_that_is_not_the_library_is_refused(tmp_path):
    text = tmp_path / NAME
    text.write_text("not a library")
    result = probe("--library", tmp_path, "--any-file")
    assert result.returncode == 3 and "cannot be loaded" in result.stdout
    other = Path(os.environ["SystemRoot"]) / "System32" / "version.dll"
    result = probe("--library", other, "--any-file")
    assert (result.returncode, result.stdout) == (3, "The file is not AMD's FSR library.\n")


def test_the_versions_are_listed_for_each_gpu():
    result = probe("--library", FAKE, "--any-file", "--list")
    assert result.returncode == 0, result.stdout
    assert result.stdout.count("GPU ") >= 1
    assert "FSR versions offered: 4.1.2, 3.1.6\n" in result.stdout
    assert "nothing was drawn" in result.stdout


@pytest.mark.parametrize("fake, code, text", [
    ("none", 5, "offers no FSR version"),
    ("refuse", 6, "failed: AMD's library could not start it: not enough memory"),
    ("crash", 6, "crashed (0xe0000001)"),
    # It accepts the work and draws nothing, which must not pass for a picture.
    ("idle", 6, "NOT BETTER"),
])
def test_what_goes_wrong_is_reported(fake, code, text):
    result = probe("--library", FAKE, "--any-file", "--device", 0, "--size", "480x360", fake=fake)
    assert (result.returncode, text in result.stdout) == (code, True), result.stdout
    if fake == "idle":
        assert "memory 3.0 MB" in result.stdout
        assert "AMD's library, warning: this is the stand-in" in result.stdout


@pytest.mark.parametrize("args", [("--size", "10x10"), ("--size", "640x480x2"), ("--device", "-1"),
                                  ("--device",), ("--unknown",)])
def test_wrong_arguments_print_the_help(args):
    result = probe(*args)
    assert result.returncode == 2 and "--library PATH" in result.stdout


@pytest.mark.skipif(not LIBRARY, reason="Set BRUTEFORCE_TEST_FSR_LIBRARY to a local copy of AMD's library")
def test_amds_library_draws_a_better_picture_and_notices_wrong_signs():
    common = ("--library", LIBRARY, "--device", 0, "--size", "960x720")
    result = probe(*common)
    assert result.returncode == 0 and "every version offered works" in result.stdout, result.stdout
    for flip in ("--flip-jitter", "--flip-motion"):
        assert "NOT BETTER" in probe(*common, flip).stdout
