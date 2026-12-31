import json
import os
from pathlib import Path
import random
import subprocess
import sys

import pytest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import launcher
import options


MENU_EXE = os.environ.get("BRUTEFORCE_TEST_MENU")
needs_menu = pytest.mark.skipif(not MENU_EXE, reason="Set BRUTEFORCE_TEST_MENU to the built menu test")


def run(*args):
    return subprocess.run([MENU_EXE, *map(str, args)], capture_output=True, text=True,
                          encoding="utf-8", timeout=60)


@needs_menu
def test_menu_keys_mouse_controller_files_and_pictures():
    result = run()
    assert (result.returncode, result.stdout) == (0, "options menu: ok\n"), result.stderr


@needs_menu
def test_without_the_launcher_there_is_no_menu(monkeypatch):
    monkeypatch.delenv("BRUTEFORCE_SETTINGS", raising=False)
    assert run("--none").returncode == 0


def random_settings(rng):
    """Some options changed, and some controls, in the launchers' spellings."""
    values = {}
    for setting in launcher.SETTINGS:
        if rng.random() < 0.6:
            values[setting.key] = rng.choice(setting.choices)[0]
    names = [options.display_key(key) for key in launcher.TABLE["keys"] if key["name"] != "escape"]
    names += [alias for key in launcher.TABLE["keys"] for alias in key.get("also", ()) if alias != "esc"]
    pads = [pad["name"] for pad in launcher.TABLE["pads"]] + ["", "Not used", "l3", "dpad up"]
    for control in launcher.CONTROLS:
        if rng.random() < 0.3:
            values[f"key_{control.name}"] = "|".join(rng.sample(names, rng.randint(0, 4)))
        if control.pad and rng.random() < 0.3:
            values[f"pad_{control.name}"] = rng.choice(pads)
    return values


@needs_menu
def test_the_menu_and_the_launcher_agree_on_every_live_variable(tmp_path):
    """The menu sets the variables of the options that apply at once itself. For
    the same settings they must be the launcher's, and so must the reasons an
    option has no effect."""
    rng = random.Random(20261231)
    cases = [{}, {"mouse_aim": "1"}, {"key_a": "Mouse Left", "mouse_aim": "1"},
             {"key_a": "no such key|Z", "pad_a": "no such button"}]
    for setting in launcher.SETTINGS:
        cases += [{setting.key: value} for value, _ in setting.choices]
    cases += [random_settings(rng) for _ in range(400)]
    paths = []
    for index, case in enumerate(cases):
        paths.append(tmp_path / f"{index}.json")
        launcher.save_settings(paths[-1], {**launcher.DEFAULTS, **case})
    result = subprocess.run(
        [MENU_EXE, "--environment", *(path.name for path in paths)], cwd=tmp_path,
        capture_output=True, text=True, encoding="utf-8", timeout=60)
    assert result.returncode == 0, result.stderr
    blocks = result.stdout.split("[")[1:]
    assert len(blocks) == len(cases)
    for case, block in zip(cases, blocks):
        lines = block.splitlines()[1:]
        menu = dict(line.split("=", 1) for line in lines if not line.startswith("unused "))
        unused = dict(line.removeprefix("unused ").split(": ", 1) for line in lines
                      if line.startswith("unused "))
        settings = launcher.validate_settings(case)
        env = launcher.game_environment(settings, {})
        for control in launcher.CONTROLS:
            # Default keys written in another way are still sent by the launcher.
            name = f"RECOMP_KEY_{control.name.upper()}"
            default = ", ".join(launcher.framework_key(k) for k in launcher.split_keys(control.keys))
            if env.get(name) == default:
                del env[name]
        assert {name: value for name, value in menu.items() if value} == {
            name: value for name, value in env.items() if name in menu}, case
        assert unused == {
            s.key: launcher.unused_reason(s, settings) for s in launcher.SETTINGS
            if launcher.unused_reason(s, settings)}, case
        # And the menu knows every variable of the parts it changes.
        for name in env:
            if launcher._managed_input_variable(name) or name.startswith(
                    ("RECOMP_PRESENT_", "RECOMP_GPU_SCALE", "RECOMP_GPU_UPSCALE", "RECOMP_GPU_FSR")):
                assert name in menu, name


@needs_menu
def test_the_launcher_reads_what_the_menu_saves_and_restarts(tmp_path):
    path = tmp_path / "Spiel ä" / "settings.json"
    values = {**launcher.DEFAULTS, "key_a": "Space|Z", "pad_a": "B", "vsync": "0"}
    launcher.save_settings(path, values)
    result = run("--change", path)
    assert result.returncode == launcher.RESTART_CODE, result.stderr
    # The exit work ran before the process ended.
    assert result.stderr.splitlines()[-1] == "exit hooks ran"
    data = json.loads(path.read_text(encoding="utf-8"))
    assert data == {"version": launcher.SETTINGS_VERSION,
                    "settings": {**values, "renderer": "vulkan", "language": "fr"}}
    assert launcher.load_settings(path) == data["settings"]
    assert [p.name for p in path.parent.iterdir()] == ["settings.json"]
    # RecompLauncher's file holds only what was changed; the menu keeps it so.
    path.write_text('{"version": 8, "settings": {"vsync": "0"}}', encoding="utf-8")
    assert run("--change", path).returncode == launcher.RESTART_CODE
    assert json.loads(path.read_text(encoding="utf-8"))["settings"] == {
        "vsync": "0", "renderer": "vulkan", "language": "fr", "hardware_renderer": "1"}
    path.unlink()
    assert run("--change", path).returncode == launcher.RESTART_CODE
    assert launcher.load_settings(path) == {
        **launcher.DEFAULTS, "renderer": "vulkan", "language": "fr"}


def test_every_text_is_complete_and_short_enough_for_a_handheld():
    table = options.load()
    tabs = {tab["name"] for tab in table["tabs"]}
    keys = [option["key"] for option in table["options"]]
    assert len(keys) == len(set(keys))
    for option in table["options"]:
        assert option["tab"] in tabs and option["applies"] in ("now", "restart")
        values = [value for value, _ in option["choices"]]
        labels = dict(option["choices"])
        assert len(values) == len(set(values)) >= 2 and option["default"] in values
        # The menu has three lines of about 95 characters for the text and the
        # default, one for a reason, and half a row for the names.
        text = f"{option['help']} Default: {labels[option['default']]}."
        assert option["help"].endswith(".") and len(text) <= 260, option["key"]
        assert len(option["label"]) <= 26 and max(map(len, labels.values())) <= 26, option["key"]
        reasons = [*option.get("unused", {}).values(), *(n["reason"] for n in option.get("needs", ()))]
        assert all(len(reason) <= 90 for reason in reasons), option["key"]
        # Each renderer that does not use the option has its reason.
        assert set(option.get("unused", {})) == launcher.RENDERERS - set(
            option.get("renderers", launcher.RENDERERS)), option["key"]
        for need in option.get("needs", ()):
            other = next(o for o in table["options"] if o["key"] == need["key"])
            assert need["value"] in dict(other["choices"]), option["key"]


def test_the_presets_are_distinct_and_one_is_the_default():
    table = options.load()
    presets = table["presets"]
    tab = [option["key"] for option in table["options"] if option["tab"] == presets["tab"]]
    assert set(presets["options"]) < set(tab)
    values = [tuple(values) for _, values in presets["choices"]]
    assert len(values) == len(set(values)) == len({label for label, _ in presets["choices"]})
    by_key = {option["key"]: option for option in table["options"]}
    for row in values:
        for key, value in zip(presets["options"], row, strict=True):
            assert value in dict(by_key[key]["choices"])
    assert launcher.preset_label(launcher.DEFAULTS) == "High"
    text = f"{presets['help']} Default: High."
    assert len(text) <= 260 and all(f" {label}: " in text for label, _ in presets["choices"])
    # A preset is not a setting of its own.
    assert presets["key"] not in by_key and presets["key"] not in launcher.DEFAULTS


def test_the_header_holds_the_table(tmp_path):
    header = tmp_path / "menu_options.h"
    assert options.main(["--header", str(header)]) == 0
    text = header.read_text(encoding="ascii")
    table = options.load()
    assert f"    {table['version']}, s_tabs, {len(table['tabs'])}," in text
    # The build configuration is the launcher's: the game has been started.
    assert '"config"' not in text
    assert text.count("static const MenuChoice ") == len(table["options"]) - 1
    assert options.main(["--check"]) == 0
