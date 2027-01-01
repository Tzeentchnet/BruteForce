#!/usr/bin/env python3
"""Windows launcher for Brute Force."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tkinter as tk
from tkinter import messagebox, ttk

import build
import options


# The options, their tabs, texts and choices, the Xbox controls and the key and
# button names: one table for this launcher, RecompLauncher and the in-game menu
# (tools/options.py).
TABLE = options.load()
SETTINGS_VERSION = TABLE["version"]

# The renderers a setting can apply to. A setting used by only some of them is
# disabled for the others, with the reason from the table (F-V4).
RENDERERS = frozenset({"cpu", "d3d11", "vulkan"})
HARDWARE = frozenset({"d3d11", "vulkan"})
D3D11_ONLY = frozenset({"d3d11"})


@dataclass(frozen=True)
class Setting:
    key: str
    tab: str
    label: str
    description: str
    choices: tuple[tuple[str, str], ...]
    default: str
    renderers: frozenset = RENDERERS
    unused: dict | None = None      # renderer: why it does not use the setting
    needs: tuple = ()               # other settings' values, each with the reason
    applies: str = "restart"        # "now" where the running game can change it


SETTINGS = tuple(
    Setting(
        option["key"], option["tab"], option["label"], option["help"],
        tuple(tuple(choice) for choice in option["choices"]), option["default"],
        frozenset(option.get("renderers", RENDERERS)), option.get("unused"),
        tuple(option.get("needs", ())), option["applies"],
    )
    for option in TABLE["options"]
)
# What the values mean (the texts are in the table):
# present_filter: one choice for both places a picture is enlarged, the window's
# presenter (RECOMP_PRESENT_FILTER, xboxrecomp patch 0059) for 480p and the CPU
# renderer, and the scaled resolve (RECOMP_GPU_UPSCALE) for a resolution below
# the window's. Smooth stays the default until FSR 1 has been reviewed in play
# (NEXTSTEPS milestone 11).
# mouse_aim: xboxrecomp's mouse layer (RECOMP_MKB with #406) in its direct look
# mode (patch 0058): the title's hook in the game's look code turns the player by
# the mouse's movement, with no top speed or ramp (FINDINGS: the player's look
# code and its turn ramp). Keys and mouse buttons stay with the bindings.
# mouse_speed: what the stick-based mouse aim stored (mouse counts for a full
# push), kept so saved settings carry over; mouse_environment turns them into a
# sensitivity, 32 / value. The default is 8 (four times the hook's 0.05 degrees
# per count): 4 felt slow with a real mouse.
# fsr_sharpness: RCAS stops, so the highest is 0.
BY_KEY = {setting.key: setting for setting in SETTINGS}
# The internal resolutions that follow the window, with the ratio of the output
# to the rendered picture per axis: AMD's for the FSR 1 quality modes.
OUTPUT_RATIOS = {"native": "1", "ultra_quality": "1.3", "quality": "1.5", "balanced": "1.7",
                 "performance": "2"}
# Settings the launcher derives from others, written so that RecompLauncher's
# conditions (exact values only, no "or") can grey out the options that need a
# hardware renderer.
DERIVED_SETTINGS = {"hardware_renderer": ("0", "1")}


# The graphics presets set several settings together; the settings file holds
# only those settings, so a preset is whatever they show.
PRESETS = TABLE["presets"]


def preset_label(values):
    """The preset these settings are, or the name of any other mix."""
    now = [values[key] for key in PRESETS["options"]]
    return next((label for label, choices in PRESETS["choices"] if choices == now),
                PRESETS["custom"])


def unused_reason(setting, values):
    """Why the setting has no effect with these settings, or None if it is used."""
    if values["renderer"] not in setting.renderers:
        return setting.unused[values["renderer"]]
    for need in setting.needs:
        if values[need["key"]] != need["value"]:
            return need["reason"]
    return None


# The title reads only the 60 Hz bit of the Xbox video settings, so offering
# the console's widescreen setting would change nothing (docs/FINDINGS.md).
BINDINGS_TAB = "Keys & buttons"
TAB_NOTES = {tab["name"]: tab["note"] for tab in TABLE["tabs"] if "note" in tab}
TAB_NOTES[BINDINGS_TAB] = (
    "The keyboard, mouse and a controller all play as player 1. Change gives a control up to "
    "four keys or mouse buttons, taking them from any other control. Game action is what each "
    "control does in the game's default layout, from its manual."
)

# ---- controls ---------------------------------------------------------------
#
# The Xbox controller's controls by the framework's names (input_map.c), each
# with its default keyboard keys and controller input. Keyboard keys reach the
# game through RECOMP_KEY_<CONTROL> (xboxrecomp #405) and controller inputs
# through RECOMP_PAD_MAP_<CONTROL> (patch 0055); both are passed only for
# controls that differ from these defaults, which are the framework's own.
# Several keys on one control are joined with "|", as RecompLauncher writes
# them. The stick directions have keys only: a controller's sticks are routed
# whole by pad_left_stick and pad_right_stick.
#
# Each control's action is what it does in the game's default controller
# layout, from the controller page of the game's manual (pages 4-5); the
# "squad" parts are the squad commands: hold the D-pad toward squad members
# to select them, then press A, B, X or Y. The launcher only shows these.

@dataclass(frozen=True)
class Control:
    name: str
    label: str
    keys: str
    pad: str | None
    action: str


CONTROLS = tuple(
    Control(control["name"], control["label"], control["keys"], control.get("pad"), control["action"])
    for control in TABLE["controls"]
)
KEYS_PER_CONTROL = 4            # INPUT_BINDINGS_PER_CONTROL
KEY_SEPARATOR = "|"
BINDING_DEFAULTS = {f"key_{c.name}": c.keys for c in CONTROLS}
BINDING_DEFAULTS.update({f"pad_{c.name}": c.pad for c in CONTROLS if c.pad})


_squash = options.squash

# The framework's key names (input_map.c's k_keys, and the generated ones).
FRAMEWORK_KEYS = frozenset(key["name"] for key in TABLE["keys"])
# Other names for those keys, squashed: RecompLauncher's (Return, Mouse Left,
# Page Up) and common spellings.
_KEY_ALIASES = {alias: key["name"] for key in TABLE["keys"] for alias in key.get("also", ())}
# How the launcher writes a key: RecompLauncher's name where it has one.
_KEY_DISPLAY = {key["name"]: options.display_key(key) for key in TABLE["keys"]}
# The Windows virtual-key code each key reports, for capturing a key press
# (Tk's keycode on Windows) and for the framework's key table.
KEY_FROM_VK = {key["vk"]: key["name"] for key in TABLE["keys"] if not key["name"].startswith("mouse")}
# Tk's mouse buttons on Windows: 1 left, 2 middle, 3 right.
KEY_FROM_TK_BUTTON = {1: "mouse1", 2: "mouse3", 3: "mouse2"}


def framework_key(name):
    """The framework's name for a key name the launcher or RecompLauncher wrote, or None."""
    squashed = _squash(name)
    squashed = _KEY_ALIASES.get(squashed, squashed)
    return squashed if squashed in FRAMEWORK_KEYS else None


def display_key(key):
    """How the launcher writes one of the framework's keys."""
    return _KEY_DISPLAY[key]


def split_keys(text):
    return [part.strip() for part in text.split(KEY_SEPARATOR) if part.strip()]


# Controller inputs, as RecompLauncher names them, to the framework's positional
# sources (input_map.c): A is the bottom face button, LB the left shoulder.
PAD_SOURCES = {pad["name"]: pad["source"] for pad in TABLE["pads"]}
PAD_NONE_LABEL = "Not used"
_PAD_ALIASES = {
    **{_squash(name): name for name in PAD_SOURCES},
    **{alias: pad["name"] for pad in TABLE["pads"] for alias in pad.get("also", ())},
}


def pad_source(name):
    """The framework source for a controller input name, "none" for an empty
    one, or None for a name that is not a controller input."""
    if not name.strip() or _squash(name) in (_squash(PAD_NONE_LABEL), "none"):
        return "none"
    canonical = _PAD_ALIASES.get(_squash(name))
    return PAD_SOURCES[canonical] if canonical else None


# The key that opens the options menu in the game. It reaches no control.
MENU_KEY = "escape"


def controls_environment(settings):
    """The RECOMP_KEY_* and RECOMP_PAD_MAP_* variables for the controls that
    differ from the defaults, and a warning for each name that was not used."""
    env, warnings = {}, []
    bindings = effective_bindings(settings)
    for control in CONTROLS:
        names = split_keys(bindings[f"key_{control.name}"])
        keys = []
        for name in names:
            key = framework_key(name)
            if key is None:
                warnings.append(f"{control.label}: the key {name!r} is not one the game can read")
            elif key == MENU_KEY:
                warnings.append(f"{control.label}: Escape opens the options menu instead")
            elif key not in keys:
                keys.append(key)
        if len(keys) > KEYS_PER_CONTROL:
            warnings.append(f"{control.label}: only the first {KEYS_PER_CONTROL} keys are used")
            keys = keys[:KEYS_PER_CONTROL]
        default = [framework_key(name) for name in split_keys(control.keys)]
        if keys != default or len(names) != len(keys):
            env[f"RECOMP_KEY_{control.name.upper()}"] = ", ".join(keys) or "none"
        if control.pad:
            value = settings[f"pad_{control.name}"]
            source = pad_source(value)
            if source is None:
                warnings.append(
                    f"{control.label}: {value!r} is not a controller input; it keeps {control.pad}"
                )
            elif source != PAD_SOURCES[control.pad]:
                env[f"RECOMP_PAD_MAP_{control.name.upper()}"] = source
    for stick in ("left", "right"):
        if settings[f"pad_{stick}_stick"] != BY_KEY[f"pad_{stick}_stick"].default:
            env[f"RECOMP_PAD_MAP_{stick.upper()}_STICK"] = settings[f"pad_{stick}_stick"]
    return env, warnings


# Settings older launchers saved and this one no longer uses: dropped when a
# settings file is read. mouse_smoothing averaged the stick-based mouse aim;
# direct look turns by the movement itself.
LEGACY_SETTINGS = frozenset({"mouse_smoothing"})
# The mouse layer's variables the launcher sets. Its other tuning variables
# (_FULL, _DZ, _ACC, _SMOOTH, _LOOK_HOLD, _TRACE ...) are left to the user;
# _FULL, _DZ, _ACC and _SMOOTH only shape the stick-based aim.
_MOUSE_VARIABLES = frozenset({
    "RECOMP_MKB", "RECOMP_MKB_KEYS", "RECOMP_MKB_LOOK", "RECOMP_MKB_SENS",
    "RECOMP_MKB_INVERT_Y",
})


# With mouse aim on, these controls also take a mouse button while their keys
# are the defaults, so the mouse can aim, shoot and zoom without a trip to the
# Controls tab: the left button fires (right trigger) and the right button
# zooms (right stick click). A button bound to any other control stays there.
MOUSE_AIM_BUTTONS = {"right_trigger": "Mouse Left", "right_thumb": "Mouse Right"}


def _framework_keys(text):
    return [framework_key(name) for name in split_keys(text)]


def effective_bindings(settings):
    """Each control's keys as the game gets them: the settings' own, plus a
    mouse button on each control of MOUSE_AIM_BUTTONS whose keys are still
    the defaults, while mouse aim is on."""
    keys = {f"key_{c.name}": settings[f"key_{c.name}"] for c in CONTROLS}
    if settings["mouse_aim"] != "1":
        return keys
    bound = {key for value in keys.values() for key in _framework_keys(value)}
    for name, button in MOUSE_AIM_BUTTONS.items():
        key = f"key_{name}"
        if (_framework_keys(keys[key]) == _framework_keys(BINDING_DEFAULTS[key])
                and framework_key(button) not in bound):
            keys[key] = KEY_SEPARATOR.join((*split_keys(keys[key]), button))
    return keys


def mouse_sensitivity(speed):
    """RECOMP_MKB_SENS for a mouse_speed value: 1 at 32 (speed 4)."""
    return f"{32 / int(speed):.4g}"


def mouse_environment(settings):
    """The RECOMP_MKB_* variables for the mouse settings. With mouse aim on, the
    layer only aims (RECOMP_MKB_KEYS=0): keys and mouse buttons are the bindings'.
    It hands the movement to the title's look hook (RECOMP_MKB_LOOK=direct)
    instead of pushing the right stick, whose top speed and ramp a mouse cannot
    use."""
    if settings["mouse_aim"] != "1":
        return {"RECOMP_MKB": "0"}
    return {
        "RECOMP_MKB": "1",
        "RECOMP_MKB_KEYS": "0",
        "RECOMP_MKB_LOOK": "direct",
        "RECOMP_MKB_SENS": mouse_sensitivity(settings["mouse_speed"]),
        "RECOMP_MKB_INVERT_Y": settings["mouse_invert_y"],
    }


def describe_keys(text):
    return ", ".join(split_keys(text)) or "Not set"


def pad_label(value):
    """The controller input as the Controls tab shows it."""
    if pad_source(value) == "none":
        return PAD_NONE_LABEL
    return _PAD_ALIASES.get(_squash(value), value)


def pad_value(label):
    return "" if label == PAD_NONE_LABEL else label


def _managed_input_variable(key):
    key = key.upper()
    if key.startswith("RECOMP_PAD_MAP_") or key in _MOUSE_VARIABLES:
        return True
    return key.startswith("RECOMP_KEY_") and key[11:].lower() in {c.name for c in CONTROLS}


DEFAULTS = {setting.key: setting.default for setting in SETTINGS}
DEFAULTS.update(BINDING_DEFAULTS)
DEFAULTS["hardware_renderer"] = "1"


class LauncherError(ValueError):
    pass


def settings_path(env=None):
    try:
        return build.data_paths(build.data_dir(env))["settings"]
    except build.BuildError as exc:
        raise LauncherError(f"{exc}; the launcher cannot save its settings") from exc


def validate_settings(values):
    if not isinstance(values, dict):
        raise LauncherError("Settings must be a JSON object")
    unknown = (set(values) - set(BY_KEY) - set(BINDING_DEFAULTS) - set(DERIVED_SETTINGS)
               - LEGACY_SETTINGS)
    if unknown:
        raise LauncherError(f"Unknown settings: {', '.join(sorted(unknown))}")
    result = DEFAULTS.copy()
    for key, value in values.items():
        if key in LEGACY_SETTINGS:
            continue
        if key in DERIVED_SETTINGS:
            if value not in DERIVED_SETTINGS[key]:
                raise LauncherError(f"Invalid value for {key}: {value!r}")
            continue
        if key in BINDING_DEFAULTS:
            # Free text, as RecompLauncher writes it; a name the game cannot
            # read is reported in the log when the game starts.
            if not isinstance(value, str) or len(value) > 200:
                raise LauncherError(f"Invalid value for {key}: {value!r}")
            result[key] = value
            continue
        if not isinstance(value, str) or value not in dict(BY_KEY[key].choices):
            raise LauncherError(f"Invalid value for {key}: {value!r}")
        result[key] = value
    # Always follows the renderer, whatever the file held.
    result["hardware_renderer"] = "0" if result["renderer"] == "cpu" else "1"
    return result


def load_settings(path):
    path = Path(path)
    if not path.exists():
        return DEFAULTS.copy()
    with path.open("r", encoding="utf-8") as stream:
        data = json.load(stream)
    if (not isinstance(data, dict) or set(data) != {"version", "settings"}
            or type(data["version"]) is not int
            or data["version"] not in range(1, SETTINGS_VERSION + 1)):
        raise LauncherError("Unsupported settings file format or version")
    settings = data["settings"]
    upgraded = data["version"] < SETTINGS_VERSION and isinstance(settings, dict)
    if upgraded:
        settings = dict(settings)
        if data["version"] == 1 and settings.get("program_near_zero", "inherit") == "inherit":
            settings["program_near_zero"] = "hud"
        if data["version"] < 4 and settings.get("audio_dsp", "xemu") == "xemu":
            settings["audio_dsp"] = "fold"
        # Version 4 files saved every key, so the old defaults cannot be told
        # apart from a deliberate choice: move them to the new defaults.
        if data["version"] < 5:
            if settings.get("visibility", "sync") == "sync":
                settings["visibility"] = "async"
            if settings.get("shader_cache", "0") == "0":
                settings["shader_cache"] = "1"
        # Version 5 (up to release v0.1.5) saved 480p, the old default, as a
        # choice: move it to 4K once. The depth and stencil aliases work only
        # at 480p, so a file using them keeps it, saved or not.
        if data["version"] < 6 and settings.get("resolution", "1") == "1":
            aliases = settings.get("depth_texture") == "1" or settings.get("stencil_alias") == "1"
            settings["resolution"] = "1" if aliases else "4.5"
        # Version 7 adds hardware_renderer, which validate_settings derives
        # from the renderer; writing it back lets RecompLauncher read it.
        # Version 8 drops the choice of leaving RECOMP_PROGRAM_NEAR_ZERO to the
        # environment, which without the variable is the legacy path.
        if settings.get("program_near_zero") == "inherit":
            settings["program_near_zero"] = "0"
    result = validate_settings(settings)
    if upgraded:
        # Write the upgrade back, so it is made once: RecompLauncher edits the
        # file's settings in place and never changes its version, and a choice
        # made after the upgrade must be kept.
        try:
            save_settings(path, result)
        except OSError:
            pass
    return result


def save_settings(path, values):
    build.write_json(path, {"version": SETTINGS_VERSION, "settings": validate_settings(values)})


def game_environment(values, base_env=None):
    settings = validate_settings(values)
    vulkan = settings["renderer"] == "vulkan"
    # An option that has no effect with the others is sent at its default, except
    # that a scaled resolution presents through the GPU and Vulkan does nothing
    # it does not use: the texture decode and alias options would stop its
    # startup, and the others would only log that they are ignored
    # (docs/RENDERING.md, Vulkan option support).
    saved = settings.copy()
    for key in ("depth_texture", "stencil_alias", "direct_present"):
        if unused_reason(BY_KEY[key], saved):
            settings[key] = "0"
    if vulkan:
        settings.update({"gpu_textures": "0", "shader_cache": "0"})
    env = dict(os.environ if base_env is None else base_env)
    env.update({
        "RECOMP_LANGUAGE": settings["language"],
        "RECOMP_GPU": settings["renderer"],
        "RECOMP_FULLSCREEN": "1" if settings["window"] == "fullscreen" else "0",
        "RECOMP_WINDOW_SCALE": settings["window_scale"],
        "RECOMP_PRESENT_FILTER": settings["present_filter"],
        "RECOMP_PRESENT_FSR_SHARPNESS": settings["fsr_sharpness"],
        "RECOMP_GPU_UPSCALE": "fsr1" if settings["present_filter"] == "fsr1" else "catmull",
        "RECOMP_GPU_FSR_SHARPNESS": settings["fsr_sharpness"],
        "RECOMP_GPU_UPSCALE_MIP_BIAS": settings["upscale_textures"],
        "RECOMP_PRESENT_VSYNC": settings["vsync"],
        "RECOMP_GPU_FRAME_LIMIT": settings["frame_limit"],
        "RECOMP_AUDIO": settings["audio"],
        "RECOMP_APU_DSP": settings["audio_dsp"],
        "RECOMP_GPU_VSH": settings["gpu_vsh"],
        "RECOMP_GPU_TEX_DECODE": settings["gpu_textures"],
        "RECOMP_GPU_PSCACHE": settings["shader_cache"],
        "RECOMP_WINDOW_CLIP": settings["window_clip"],
        "RECOMP_GPU_ZPASS": settings["visibility"],
        # The stencil alias rejects other formats read over tracked depth, so
        # it needs depth texture aliases for shadow maps (0x2E) to draw.
        "RECOMP_GPU_DEPTH_TEXTURE": (
            "1" if "1" in (settings["depth_texture"], settings["stencil_alias"]) else "0"
        ),
        "RECOMP_GPU_STENCIL_ALIAS": settings["stencil_alias"],
        "RECOMP_GPU_SCALE": (
            "native" if settings["resolution"] in OUTPUT_RATIOS else settings["resolution"]
        ),
        "RECOMP_GPU_MIPS": "0" if settings["texture_filtering"] == "0" else "1",
        "RECOMP_GPU_ANISO": "1" if settings["texture_filtering"] == "aniso" else "0",
        "RECOMP_GPU_DIRECT_PRESENT": (
            "1" if settings["resolution"] != "1" and not vulkan else settings["direct_present"]
        ),
    })
    if vulkan:
        # Native Vulkan presentation; 0 is the CPU-presented diagnostic.
        env["RECOMP_VULKAN_PRESENT"] = "1"
    # The game refuses a fixed output or a ratio with a fixed resolution.
    for key in tuple(env):
        if key.upper() == "RECOMP_GPU_SCALE_RATIO" or (
            key.upper() == "RECOMP_GPU_OUTPUT" and settings["resolution"] not in OUTPUT_RATIOS
        ):
            del env[key]
    if settings["resolution"] in OUTPUT_RATIOS:
        env["RECOMP_GPU_SCALE_RATIO"] = OUTPUT_RATIOS[settings["resolution"]]
    # The Controls tab decides every control it lists: a variable inherited
    # from the environment for one of them would apply over the defaults.
    for key in tuple(env):
        if _managed_input_variable(key):
            del env[key]
    env.update(controls_environment(settings)[0])
    env.update(mouse_environment(settings))
    if settings["program_near_zero"] in ("1", "hud") and env.get(
        "RECOMP_CLIP_NEAR_Z", ""
    ).startswith("0"):
        raise LauncherError(
            "HUD-safe and screen-zero clipping require RECOMP_CLIP_NEAR_Z to remain enabled"
        )
    env["RECOMP_PROGRAM_NEAR_ZERO"] = settings["program_near_zero"]
    return env


# The game's line when an explicit Vulkan startup fails (src/main.c,
# configure_renderer): the status, the stage and the reason.
_VULKAN_STARTUP_FAILURE = re.compile(
    r"\[GPU\] explicit Vulkan startup "
    r"(unavailable|invalid configuration|initialization failed|unknown failure) "
    r"at (.+?): (.*)"
)


def vulkan_startup_failure(log_path):
    """The reason Vulkan could not start, from the game's log, or None."""
    try:
        with Path(log_path).open("r", encoding="utf-8", errors="replace") as log:
            for line in log:
                match = _VULKAN_STARTUP_FAILURE.search(line)
                if match:
                    status, stage, reason = match.groups()
                    return f"{reason} ({status} at stage {stage})"
    except OSError:
        pass
    return None


# The game exits with this to be started again with the settings its options
# menu saved.
RESTART_CODE = 75


def start_game(values, base_env=None, log_path=None, settings_file=None):
    """Start the game with these settings. Its options menu reads and saves
    settings_file; without one there is no menu."""
    settings = validate_settings(values)
    command, boot_dir, env = build.prepare_game_run(
        config=settings["config"],
        experimental_tutorial=True,
        base_env=game_environment(settings, base_env),
    )
    env = dict(env)
    env.pop("BRUTEFORCE_SETTINGS", None)
    if settings_file is not None:
        env["BRUTEFORCE_SETTINGS"] = str(settings_file)
    if log_path is None:
        log_path, log_mode = boot_dir / "launcher.log", "x"
    else:
        log_path, log_mode = Path(log_path), "w"
        log_path.parent.mkdir(parents=True, exist_ok=True)
    with log_path.open(log_mode, encoding="utf-8") as log:
        log.write("Brute Force launcher: game stdout and stderr\n")
        for warning in controls_environment(settings)[1]:
            log.write(f"Brute Force launcher: controls: {warning}\n")
        log.flush()
        process = subprocess.Popen(
            command, cwd=boot_dir, env=env, stdin=subprocess.DEVNULL,
            stdout=log, stderr=subprocess.STDOUT,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
    return process, log_path


def scroll_hint_text(above, below):
    """The line under the controls table: how many rows are out of view."""
    def rows(count):
        return f"{count} more control{'s' if count != 1 else ''}"
    how = "scroll with the mouse wheel or the scroll bar"
    if above and below:
        return f"\u25b2 {rows(above)} above, \u25bc {rows(below)} below: {how}."
    if below:
        return f"\u25bc {rows(below)} below: {how}."
    if above:
        return f"\u25b2 {rows(above)} above: scroll up to see them."
    return ""


class KeyDialog:
    """Asks for a control's keys: up to four key presses or mouse clicks in
    the box. The first press replaces the keys the control had."""

    def __init__(self, parent, control, current):
        self.result = None
        self.keys = [name for name in split_keys(current)]
        self.fresh = True
        self.window = window = tk.Toplevel(parent)
        window.title(f"Keys for {control.label}")
        window.transient(parent)
        window.resizable(False, False)
        body = ttk.Frame(window, padding=12)
        body.pack(fill="both", expand=True)
        ttk.Label(
            body, wraplength=360,
            text=f"Press up to {KEYS_PER_CONTROL} keys for {control.label}, or click a mouse "
                 "button inside the box. The first press replaces the current keys.",
        ).pack(anchor="w")
        self.shown = tk.StringVar(value=describe_keys(current))
        self.box = tk.Label(
            body, textvariable=self.shown, relief="sunken", width=40, height=3,
            takefocus=1, background="white",
        )
        self.box.pack(fill="x", pady=8)
        self.note = ttk.Label(body, text="")
        self.note.pack(anchor="w")
        buttons = ttk.Frame(body)
        buttons.pack(fill="x", pady=(8, 0))
        # Buttons take no focus, so Space and Return reach the box as keys.
        ttk.Button(buttons, text="Clear", command=self.clear, takefocus=0).pack(side="left")
        ttk.Button(buttons, text="Cancel", command=self.cancel, takefocus=0).pack(side="right")
        ttk.Button(buttons, text="OK", command=self.ok, takefocus=0).pack(side="right", padx=8)
        self.box.bind("<KeyPress>", self.on_key)
        self.box.bind("<ButtonPress>", self.on_button)
        window.protocol("WM_DELETE_WINDOW", self.cancel)
        self.box.focus_set()
        try:
            window.grab_set()
        except tk.TclError:
            pass                        # not viewable yet (a test); the dialog still works

    def on_key(self, event):
        self.press(KEY_FROM_VK.get(event.keycode))
        return "break"                  # not Tab traversal, not Alt menus

    def on_button(self, event):
        self.box.focus_set()
        self.press(KEY_FROM_TK_BUTTON.get(event.num))
        return "break"

    def press(self, key):
        if key is None:
            self.note.configure(text="The game can't read that key.")
            return
        if key == MENU_KEY:
            self.note.configure(text="Escape opens the options menu in the game.")
            return
        if self.fresh:
            self.keys, self.fresh = [], False
        name = display_key(key)
        if any(framework_key(k) == key for k in self.keys):
            return
        if len(self.keys) >= KEYS_PER_CONTROL:
            self.note.configure(text=f"At most {KEYS_PER_CONTROL} keys; press Clear to start again.")
            return
        self.keys.append(name)
        self.note.configure(text="")
        self.shown.set(describe_keys(KEY_SEPARATOR.join(self.keys)))

    def clear(self):
        self.keys, self.fresh = [], False
        self.shown.set(describe_keys(""))

    def ok(self):
        self.result = list(self.keys)
        self.window.destroy()

    def cancel(self):
        self.window.destroy()


class Launcher:
    def __init__(self, root, path, values):
        self.root = root
        self.path = Path(path)
        self.executor = ThreadPoolExecutor(max_workers=1)
        self.future = None
        self.process = None
        self.log_path = None
        self.variables = {}
        self.boxes = {}
        self.notes = {}             # each setting's description label
        self.key_values = {}        # key_<control>: its keys as saved ("W|Numpad8")
        self.key_labels = {}        # key_<control>: the keys as shown
        self.key_buttons = {}
        self.pad_variables = {}     # pad_<control>: the controller input shown
        self.pad_boxes = {}
        settings = validate_settings(values)

        root.title("Brute Force Launcher")
        root.geometry("860x650")
        root.minsize(760, 540)
        root.protocol("WM_DELETE_WINDOW", self.close)

        header = ttk.Frame(root, padding=(16, 12, 16, 4))
        header.pack(fill="x")
        ttk.Label(header, text="Brute Force", font=("Segoe UI", 18, "bold")).pack(anchor="w")
        ttk.Label(
            header,
            text="Most of these options can also be changed in the game: press Escape, or hold RB and "
                 "press Start on a controller.",
            wraplength=760,
        ).pack(anchor="w")

        # The wheel would change a box it is over while its tab scrolls.
        root.unbind_class("TCombobox", "<MouseWheel>")
        notebook = ttk.Notebook(root)
        notebook.pack(fill="both", expand=True, padx=12, pady=8)
        frames = {}
        rows = {}
        self.tab_canvases = {}
        for tab in (tab["name"] for tab in TABLE["tabs"]):
            if tab == BINDINGS_TAB:         # its table scrolls by itself
                frame = ttk.Frame(notebook, padding=12)
                notebook.add(frame, text=tab)
            else:
                frame = self.add_scrolling_tab(notebook, tab)
            frame.columnconfigure(0, weight=1)
            frames[tab] = frame
            rows[tab] = 0
            if tab in TAB_NOTES:
                ttk.Label(frame, text=TAB_NOTES[tab], wraplength=690).grid(
                    row=0, column=0, columnspan=2, sticky="w", pady=(0, 8)
                )
                rows[tab] = 1

        def add_box(key, tab, label, choices, shown, changed):
            frame, row = frames[tab], rows[tab]
            variable = tk.StringVar(value=shown)
            ttk.Label(frame, text=label).grid(row=row, column=0, sticky="w", pady=(5, 0))
            box = ttk.Combobox(
                frame, textvariable=variable, values=choices, state="readonly", width=28,
            )
            box.grid(row=row, column=1, sticky="e", padx=(12, 0), pady=(5, 0))
            box.bind("<<ComboboxSelected>>", changed)
            note = ttk.Label(frame, wraplength=690)
            note.grid(row=row + 1, column=0, columnspan=2, sticky="w", pady=(0, 5))
            self.notes[key] = note
            self.boxes[key] = box
            rows[tab] += 2
            return variable

        self.preset = add_box(
            PRESETS["key"], PRESETS["tab"], PRESETS["label"],
            [label for label, _ in PRESETS["choices"]], preset_label(settings), self.choose_preset,
        )
        for setting in SETTINGS:
            labels = dict(setting.choices)
            # A choice can make others useless, and mouse aim shows in the keys.
            self.variables[setting.key] = add_box(
                setting.key, setting.tab, setting.label, list(labels.values()),
                labels[settings[setting.key]], self.refresh,
            )
        self.build_controls(frames[BINDINGS_TAB], rows[BINDINGS_TAB], settings)

        # Footer and status are packed before the notebook, so a tall tab
        # cannot push the Play button out of the window.
        footer = ttk.Frame(root, padding=(12, 4, 12, 12))
        ttk.Button(footer, text="Restore defaults", command=self.defaults).pack(side="left")
        ttk.Button(footer, text="Save settings", command=self.save).pack(side="left", padx=8)
        self.log_button = ttk.Button(footer, text="Open last log", command=self.open_log, state="disabled")
        self.log_button.pack(side="left")
        self.play_button = ttk.Button(footer, text="Play", command=self.play)
        self.play_button.pack(side="right")
        self.status = ttk.Label(root, text="Settings are saved when you press Play.", padding=(12, 0, 12, 6))
        self.status.pack(fill="x", side="bottom", before=notebook)
        footer.pack(fill="x", side="bottom", before=notebook)
        self.refresh()

    def add_scrolling_tab(self, notebook, tab):
        """A tab whose rows scroll when the window is not high enough for them."""
        outer = ttk.Frame(notebook)
        outer.rowconfigure(0, weight=1)
        outer.columnconfigure(0, weight=1)
        background = ttk.Style(outer).lookup("TFrame", "background")
        canvas = tk.Canvas(outer, highlightthickness=0, background=background)
        bar = tk.Scrollbar(outer, orient="vertical", command=canvas.yview)
        frame = ttk.Frame(canvas, padding=12)
        window = canvas.create_window((0, 0), window=frame, anchor="nw")
        frame.bind("<Configure>", lambda _e: canvas.configure(scrollregion=canvas.bbox("all")))
        canvas.bind("<Configure>", lambda event: canvas.itemconfigure(window, width=event.width))

        def scrolled(first, last):
            bar.set(first, last)
            if float(first) <= 0 and float(last) >= 1:
                bar.grid_remove()
            else:
                bar.grid()
        canvas.configure(yscrollcommand=scrolled)
        canvas.grid(row=0, column=0, sticky="nsew")
        bar.grid(row=0, column=1, sticky="ns")
        self.scroll_with_wheel(canvas)
        notebook.add(outer, text=tab)
        self.tab_canvases[tab] = canvas
        return frame

    @staticmethod
    def scroll_with_wheel(canvas):
        def wheel(event):
            if canvas.yview() != (0.0, 1.0):
                canvas.yview_scroll(-1 if event.delta > 0 else 1, "units")
        canvas.bind("<Enter>", lambda _e: canvas.bind_all("<MouseWheel>", wheel))
        canvas.bind("<Leave>", lambda _e: canvas.unbind_all("<MouseWheel>"))

    def build_controls(self, frame, row, settings):
        """The bindings table: each control's keys and controller input."""
        frame.rowconfigure(row, weight=1)
        # A bordered box with the scroll bar against the table, and a line
        # under it counting the controls scrolled out of view, so it is plain
        # that the table scrolls.
        outer = ttk.Frame(frame, relief="solid", borderwidth=1)
        outer.grid(row=row, column=0, columnspan=2, sticky="nsw", pady=(8, 0))
        outer.rowconfigure(1, weight=1)
        # The headings stay above the scrolling rows; their columns are sized
        # to the table's below.
        header = ttk.Frame(outer, padding=(6, 4, 6, 0))
        header.grid(row=0, column=0, columnspan=2, sticky="ew")
        canvas = tk.Canvas(outer, highlightthickness=0, height=200)
        # The classic scroll bar, with arrow buttons: the themed one is a thin
        # line on Windows 11 until the pointer is over it.
        bar = tk.Scrollbar(outer, orient="vertical", command=canvas.yview)
        table = ttk.Frame(canvas, padding=(6, 4, 6, 4))
        table.bind("<Configure>", lambda _e: canvas.configure(scrollregion=canvas.bbox("all")))
        canvas.create_window((0, 0), window=table, anchor="nw")
        self.controls_canvas, self.controls_table = canvas, table
        self.scroll_hint = ttk.Label(frame, text="", font=("Segoe UI", 9, "bold"))
        self.scroll_hint.grid(row=row + 1, column=0, columnspan=2, sticky="w", pady=(2, 0))

        def scrolled(first, last):
            bar.set(first, last)
            self.show_scroll_hint()
        canvas.configure(yscrollcommand=scrolled)
        canvas.grid(row=1, column=0, sticky="nsw")
        bar.grid(row=1, column=1, sticky="ns")

        self.scroll_with_wheel(canvas)

        headings = ("Xbox control", "Game action", "Keyboard and mouse", "", "Controller")
        for column, text in enumerate(headings):
            ttk.Label(header, text=text, font=("Segoe UI", 9, "bold")).grid(
                row=0, column=column, sticky="w", padx=(0, 12), pady=(0, 4)
            )
        self.controls_header = header
        pad_labels = [PAD_NONE_LABEL, *PAD_SOURCES]
        for index, control in enumerate(CONTROLS, start=1):
            ttk.Label(table, text=control.label).grid(row=index, column=0, sticky="w", padx=(0, 12))
            ttk.Label(table, text=control.action, wraplength=210).grid(
                row=index, column=1, sticky="w", padx=(0, 12)
            )
            key = f"key_{control.name}"
            self.key_values[key] = settings[key]
            self.key_labels[key] = tk.StringVar(value=describe_keys(settings[key]))
            ttk.Label(table, textvariable=self.key_labels[key], width=22).grid(
                row=index, column=2, sticky="w", padx=(0, 6)
            )
            button = ttk.Button(table, text="Change...", command=lambda c=control: self.change_keys(c))
            button.grid(row=index, column=3, sticky="w", padx=(0, 12), pady=1)
            self.key_buttons[key] = button
            if control.pad:
                pad = f"pad_{control.name}"
                self.pad_variables[pad] = tk.StringVar(value=pad_label(settings[pad]))
                box = ttk.Combobox(
                    table, textvariable=self.pad_variables[pad], values=pad_labels,
                    state="readonly", width=18,
                )
                box.grid(row=index, column=4, sticky="w")
                self.pad_boxes[pad] = box
        table.update_idletasks()
        header.update_idletasks()
        for column in range(len(headings)):
            width = max(table.grid_bbox(column, 1, column, table.grid_size()[1] - 1)[2],
                        header.grid_bbox(column, 0)[2])
            table.columnconfigure(column, minsize=width)
            header.columnconfigure(column, minsize=width)
        table.update_idletasks()
        canvas.configure(width=table.winfo_reqwidth())
        ttk.Button(frame, text="Reset controls", command=self.reset_controls).grid(
            row=row + 2, column=0, sticky="w", pady=(8, 0)
        )

    def show_scroll_hint(self):
        """Count the table's rows above and below the visible part."""
        canvas, table = self.controls_canvas, self.controls_table
        top = canvas.canvasy(0)
        bottom = canvas.canvasy(canvas.winfo_height())
        above = below = 0
        for row in range(1, table.grid_size()[1]):
            _x, y, _w, height = table.grid_bbox(0, row)
            if height <= 0:
                continue
            if y + height / 2 < top:
                above += 1
            elif y + height / 2 > bottom:
                below += 1
        self.scroll_hint.configure(text=scroll_hint_text(above, below))

    def aim_on(self):
        return self.variables["mouse_aim"].get() == dict(BY_KEY["mouse_aim"].choices)["1"]

    def shown_keys(self):
        """The keys as the game will get them, mouse-aim trigger buttons included."""
        return effective_bindings({**self.key_values, "mouse_aim": "1" if self.aim_on() else "0"})

    def show_keys(self):
        for key, value in self.shown_keys().items():
            self.key_labels[key].set(describe_keys(value))

    def change_keys(self, control):
        dialog = KeyDialog(self.root, control, self.shown_keys()[f"key_{control.name}"])
        self.root.wait_window(dialog.window)
        if dialog.result is not None:
            self.assign_keys(control, dialog.result)

    def assign_keys(self, control, names):
        """Give a control these keys, taking them off any other control."""
        chosen = {framework_key(name) for name in names} - {None}
        before = self.shown_keys()
        for other in CONTROLS:
            if other is not control:
                key = f"key_{other.name}"
                kept = [name for name in split_keys(self.key_values[key])
                        if framework_key(name) not in chosen]
                self.key_values[key] = KEY_SEPARATOR.join(kept)
        # The defaults with the mouse-aim button are kept as the defaults, so
        # the button still follows the Mouse aim switch.
        button = MOUSE_AIM_BUTTONS.get(control.name)
        value = KEY_SEPARATOR.join(names)
        if (button and self.aim_on()
                and _framework_keys(value) == _framework_keys(f"{control.keys}{KEY_SEPARATOR}{button}")):
            value = control.keys
        self.key_values[f"key_{control.name}"] = value
        after = self.shown_keys()
        self.show_keys()
        taken = [other.label for other in CONTROLS if other is not control
                 and before[f"key_{other.name}"] != after[f"key_{other.name}"]]
        message = f"{control.label}: {describe_keys(after[f'key_{control.name}'])}."
        if taken:
            message += f" Taken from {', '.join(taken)}."
        self.status.configure(text=message)

    def set_keys(self, control, names):
        self.key_values[f"key_{control.name}"] = KEY_SEPARATOR.join(names)
        self.show_keys()

    def reset_controls(self, announce=True):
        for control in CONTROLS:
            self.set_keys(control, split_keys(control.keys))
            if control.pad:
                self.pad_variables[f"pad_{control.name}"].set(pad_label(control.pad))
        self.refresh()
        if announce:
            self.status.configure(text="Keys and buttons reset; save them or press Play.")

    def current_settings(self):
        result = {}
        for setting in SETTINGS:
            label = self.variables[setting.key].get()
            values = {text: value for value, text in setting.choices}
            if label not in values:
                raise LauncherError(f"Invalid selection for {setting.label}: {label!r}")
            result[setting.key] = values[label]
        result.update(self.key_values)
        for pad, variable in self.pad_variables.items():
            result[pad] = pad_value(variable.get())
        return validate_settings(result)

    @staticmethod
    def describe(setting, reason=None):
        """The setting's text: what it does, its default, and why it has no effect."""
        default = dict(setting.choices)[setting.default]
        return f"{setting.description} Default: {default}." + (f" {reason}" if reason else "")

    def refresh(self, _event=None):
        values = {}
        for setting in SETTINGS:
            shown = {text: value for value, text in setting.choices}
            values[setting.key] = shown[self.variables[setting.key].get()]
        for setting in SETTINGS:
            reason = unused_reason(setting, values)
            self.boxes[setting.key].configure(state="disabled" if reason else "readonly")
            self.notes[setting.key].configure(text=self.describe(setting, reason))
        self.preset.set(preset_label(values))
        reason = unused_reason(BY_KEY[PRESETS["options"][0]], values)
        self.boxes[PRESETS["key"]].configure(state="disabled" if reason else "readonly")
        self.notes[PRESETS["key"]].configure(
            text=f"{PRESETS['help']} Default: {preset_label(DEFAULTS)}." + (f" {reason}" if reason else "")
        )
        self.show_keys()

    def choose_preset(self, _event=None):
        for key, value in zip(PRESETS["options"], dict(PRESETS["choices"])[self.preset.get()]):
            self.variables[key].set(dict(BY_KEY[key].choices)[value])
        self.refresh()

    def show_settings(self, values):
        settings = validate_settings(values)
        for setting in SETTINGS:
            self.variables[setting.key].set(dict(setting.choices)[settings[setting.key]])
        for key in self.key_values:
            self.key_values[key] = settings[key]
        for pad, variable in self.pad_variables.items():
            variable.set(pad_label(settings[pad]))
        self.refresh()

    def defaults(self):
        for setting in SETTINGS:
            self.variables[setting.key].set(dict(setting.choices)[setting.default])
        self.reset_controls(announce=False)
        self.refresh()
        self.status.configure(text="Defaults restored; save them or press Play.")

    def save(self):
        try:
            save_settings(self.path, self.current_settings())
        except (OSError, LauncherError) as exc:
            messagebox.showerror("Brute Force", f"Could not save settings:\n{exc}", parent=self.root)
            return False
        self.status.configure(text=f"Settings saved to {self.path}")
        return True

    def play(self):
        if self.future is not None or self.process is not None or not self.save():
            return
        self.play_button.configure(state="disabled")
        self.status.configure(text="Validating the build and starting the game...")
        self.start()

    def start(self):
        self.future = self.executor.submit(
            start_game, self.current_settings(), settings_file=self.path
        )
        self.root.after(100, self.check_start)

    def check_start(self):
        if not self.future.done():
            self.root.after(100, self.check_start)
            return
        error = self.future.exception()
        if error is not None:
            self.future = None
            self.root.deiconify()
            self.play_button.configure(state="normal")
            self.status.configure(text="The game did not start.")
            messagebox.showerror(
                "Brute Force", f"Could not start the game:\n{type(error).__name__}: {error}",
                parent=self.root,
            )
            return
        self.process, self.log_path = self.future.result()
        self.future = None
        self.log_button.configure(state="normal")
        self.status.configure(text=f"Game running. Output: {self.log_path}")
        self.root.withdraw()
        self.root.after(500, self.watch_game)

    def watch_game(self):
        code = self.process.poll()
        if code is None:
            self.root.after(500, self.watch_game)
            return
        self.process = None
        # The options menu may have changed the settings.
        try:
            self.show_settings(load_settings(self.path))
        except (OSError, ValueError) as exc:
            print(f"Error: settings: {exc}", file=sys.stderr)
        else:
            if code == RESTART_CODE:
                self.start()
                return
        self.root.deiconify()
        self.play_button.configure(state="normal")
        self.status.configure(text=f"Game exited with code {code}. Output: {self.log_path}")
        if code:
            failure = vulkan_startup_failure(self.log_path)
            if failure:
                message = (f"Vulkan could not start: {failure}\n\nChoose Direct3D 11 as the "
                           f"renderer to play without it.\n\nLog: {self.log_path}")
            else:
                message = f"The game exited with code {code}.\n\nLog: {self.log_path}"
            messagebox.showerror("Brute Force", message, parent=self.root)

    def open_log(self):
        try:
            os.startfile(self.log_path)
        except OSError as exc:
            messagebox.showerror("Brute Force", f"Could not open the log:\n{exc}", parent=self.root)

    def close(self):
        if self.future is not None and not self.future.done():
            messagebox.showinfo("Brute Force", "Please wait for the launch to finish.", parent=self.root)
            return
        self.executor.shutdown(wait=False)
        self.root.destroy()


# Exit codes of --play when the game cannot start; recomplauncher.json explains them.
# RESTART_CODE never leaves the launcher: the game exits with it when the player
# chooses to restart it from the options menu (src/menu/menu.h).
PLAY_START_FAILED = 120
PLAY_SETTINGS_INVALID = 121
PLAY_VULKAN_FAILED = 122


def play(config=None, log_path=None, base_env=None):
    """Start the game with the saved settings and wait for it to close.

    The game's output goes to bruteforce.log in the data folder's logs folder
    unless log_path is given.
    """
    code = RESTART_CODE
    while code == RESTART_CODE:
        try:
            path = settings_path(base_env)
            values = load_settings(path)
            if config is not None:
                values = {**values, "config": config}
            if log_path is None:
                log_path = build.data_paths(build.data_dir(base_env))["logs"] / "bruteforce.log"
            process, log = start_game(values, base_env, log_path, settings_file=path)
        except (LauncherError, json.JSONDecodeError) as exc:
            print(f"Error: settings: {exc}", file=sys.stderr)
            return PLAY_SETTINGS_INVALID
        except (build.BuildError, OSError) as exc:
            print(f"Error: {exc}", file=sys.stderr)
            return PLAY_START_FAILED
        print(f"Game output: {log}", flush=True)
        code = process.wait()
    if code and values["renderer"] == "vulkan":
        failure = vulkan_startup_failure(log)
        if failure:
            print(f"Error: Vulkan could not start: {failure}", file=sys.stderr)
            return PLAY_VULKAN_FAILED
    return code


def run_headless(argv):
    parser = argparse.ArgumentParser(
        prog="Brute Force.cmd",
        description="Set up or start Brute Force without the launcher window, for other launchers.",
    )
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument(
        "--prepare", action="store_true",
        help="set the game up without prompts and print progress lines",
    )
    mode.add_argument(
        "--play", action="store_true", help="start the game with the saved launcher settings",
    )
    parser.add_argument(
        "--game", metavar="XISO",
        help="with --prepare: the disc image; omit to reuse the files already extracted",
    )
    parser.add_argument("--config", choices=("Release", "Debug", "RelWithDebInfo"))
    parser.add_argument(
        "--log", metavar="FILE", type=Path,
        help="with --play: write the game's output here instead of the data folder's logs",
    )
    parser.add_argument(
        "--data", metavar="DIR", type=Path,
        help="with --play: the folder for settings, saves, caches and logs "
             "(default: BRUTEFORCE_DATA, RECOMPLAUNCHER_DATA, then %%LOCALAPPDATA%%\\BruteForce)",
    )
    args = parser.parse_args(argv)
    if args.prepare:
        for name in ("log", "data"):
            if getattr(args, name) is not None:
                parser.error(f"--{name} is only used with --play")
        command = ["prepare", "--config", args.config or "Release"]
        if args.game:
            command += ["--disc", args.game]
        return build.main(command)
    if args.game is not None:
        parser.error("--game is only used with --prepare")
    env = None
    if args.data is not None:
        env = {**os.environ, "BRUTEFORCE_DATA": str(args.data.resolve())}
    return play(args.config, args.log, env)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv:
        return run_headless(argv)
    root = tk.Tk()
    try:
        path = settings_path()
        values = load_settings(path)
    except (OSError, ValueError) as exc:
        root.withdraw()
        messagebox.showerror(
            "Brute Force",
            f"Could not load launcher settings:\n{exc}\n\n"
            "The existing settings file was not changed. Correct or remove it before retrying.",
            parent=root,
        )
        root.destroy()
        return 1
    Launcher(root, path, values)
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
