import csv
import os
from pathlib import Path
import subprocess
import sys

import pytest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import draw_census


EXE = os.environ.get("BRUTEFORCE_TEST_DRAW_CENSUS")


@pytest.mark.skipif(not EXE, reason="Set BRUTEFORCE_TEST_DRAW_CENSUS to the built census test")
def test_draws_are_matched_with_the_frame_before(tmp_path):
    path = tmp_path / "census.csv"
    result = subprocess.run([EXE], env={**os.environ, "RECOMP_GPU_DRAW_CENSUS": str(path)},
                            capture_output=True, text=True, timeout=30)
    assert (result.returncode, result.stdout) == (0, "draw census: ok\n"), result.stderr
    rows = list(csv.DictReader(path.open()))
    frames = {}
    for row in rows:
        key = (row["kind"], row["match"], int(row["still"]))
        frames.setdefault(int(row["flip"]), {})[key] = (
            int(row["draws"]), int(row["pixels"]), int(row["unknown"]))
        assert row["target"] == "640x480"
    flips = sorted(frames)
    assert len(flips) == 43 and flips[:3] == [1, 4, 5]
    assert frames[1] == {("solid", "none", 0): (4, 1350, 0), ("blended", "none", 0): (1, 7, 0),
                         ("screen", "-", 0): (1, 9, 0)}
    assert frames[4] == {
        ("solid", "one", 1): (1, 1000, 0),      # the wall, counted late
        ("solid", "order", 1): (1, 100, 0), ("solid", "order", 0): (1, 200, 0),
        ("solid", "shape", 0): (1, 50, 0), ("solid", "none", 0): (1, 5, 0),
        ("blended", "one", 0): (1, 7, 0), ("cpu", "-", 0): (1, 11, 0)}
    assert frames[5] == {("solid", "one", 0): (1, 900, 0), ("solid", "count", 0): (1, 200, 0),
                         ("hidden", "none", 0): (1, 0, 1)}
    # The draw that was never counted did not hold up the frames after it.
    assert frames[6][("solid", "none", 0)] == (1, 0, 1)
    assert [int(row["flips"]) for row in rows if row["flip"] == "4"] == [3] * 7
    assert "[GPU-CENSUS] 43 frames, 52 solid draws: one 80.8%" in result.stderr

    text = draw_census.summary(path)
    assert text.startswith("42 frames in ")
    assert "count" in text and "1 solid draws have no pixel count" in text


def test_the_file_must_be_writable(tmp_path):
    if not EXE:
        pytest.skip("Set BRUTEFORCE_TEST_DRAW_CENSUS to the built census test")
    result = subprocess.run([EXE], env={**os.environ, "RECOMP_GPU_DRAW_CENSUS": str(tmp_path)},
                            capture_output=True, text=True, timeout=30)
    assert result.returncode == 1 and "cannot create the RECOMP_GPU_DRAW_CENSUS file" in result.stderr


HEADER = "flip,t_us,flips,hash_us,target,kind,match,still,draws,vertices,pixels,unknown\n"


def test_the_summary_names_what_can_be_matched(tmp_path):
    path = tmp_path / "census.csv"
    path.write_text(HEADER + "".join([
        "1,0,1,500,640x480,solid,none,0,9,90,900,0\n",
        # A shadow map is another target, however many draws it has.
        "3,1000000,2,300,512x512,solid,one,1,50,500,10,0\n",
        "3,1000000,2,300,640x480,solid,one,1,6,60,600,0\n",
        "3,1000000,2,300,640x480,solid,order,0,2,20,300,0\n",
        "3,1000000,2,300,640x480,solid,shape,0,2,20,100,0\n",
        "3,1000000,2,300,640x480,blended,none,0,1,10,76800,0\n",
        "5,12000000,2,700,640x480,solid,none,0,10,100,1000,0\n",
        "7,13000000,2,700,640x480,solid,one",
    ]))
    lines = draw_census.summary(path).splitlines()
    assert lines[0] == "2 frames in 11.0 s, 2.00 flips each, into 640x480"
    assert "0.70 ms per frame" in lines[1]
    table = {line.split()[0]: line.split()[1:3] for line in lines[5:10]}
    assert table == {"one": ["30.0%", "30.0%"], "order": ["10.0%", "15.0%"],
                     "count": ["0.0%", "0.0%"], "shape": ["10.0%", "5.0%"],
                     "none": ["50.0%", "50.0%"]}
    assert "30.0% are matched and did not move" in lines[10]
    assert any("blended" in line and "12.5% of the screen" in line for line in lines)
    assert [line.split() for line in lines[-2:]] == [
        ["0", "s", "1", "frames", "90.0%", "33.3%", "25.0%"],
        ["10", "s", "1", "frames", "0.0%", "-", "0.0%"]]


@pytest.mark.parametrize("text", [HEADER, HEADER + "1,0,1,5,640x480,screen,-,0,9,90,900,0\n",
                                  HEADER + "1,0,1,5,640x480,solid,none,0,9,90,900,0\n"])
def test_a_file_without_two_frames_is_refused(tmp_path, text):
    path = tmp_path / "census.csv"
    path.write_text(text)
    with pytest.raises(ValueError):
        draw_census.summary(path)
