import os
from pathlib import Path
import subprocess

import pytest


EXE = os.environ.get("BRUTEFORCE_TEST_GUEST_SNAPSHOT")
XBE = Path(__file__).resolve().parents[1] / ".deps/xboxrecomp/tools/conformance/test.xbe"


@pytest.mark.skipif(
    not EXE, reason="set BRUTEFORCE_TEST_GUEST_SNAPSHOT to the native snapshot fixture"
)
def test_guest_memory_is_compared_in_place():
    result = subprocess.run(
        [EXE, str(XBE)], capture_output=True, text=True, check=False, timeout=60
    )
    assert result.returncode == 0, result.stderr[-2000:]
    assert "guest memory compared in place: ok" in result.stdout
