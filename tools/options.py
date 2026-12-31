#!/usr/bin/env python3
"""The game options' one table, src/menu/options.json, and what is made from it.

The launcher reads the table itself. RecompLauncher's settings in
recomplauncher.json are written from it (--manifest), and the build turns it into
the header the in-game menu is compiled with (--header).
"""

import argparse
import json
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "src" / "menu" / "options.json"
MANIFEST = ROOT / "recomplauncher.json"
RENDERERS = ("cpu", "d3d11", "vulkan")


def load(path=TABLE):
    with Path(path).open(encoding="utf-8") as stream:
        return json.load(stream)


# ---- recomplauncher.json ----------------------------------------------------

BINDINGS_HELP = {
    "keyboard": "The keys for each Xbox control, up to four each, named with what the control does "
                "in the game. Mouse buttons work too; the mouse wheel doesn't. Escape opens the "
                "options menu in the game.",
    "controller": "The button of your controller that presses each Xbox button. Black and White are "
                  "the shoulder buttons.",
}


def _when(option):
    """RecompLauncher greys an option out unless these keys have these values.
    It compares exact values only, so options for either hardware renderer use
    hardware_renderer, which the launcher and the menu keep up to date."""
    renderers = option.get("renderers", list(RENDERERS))
    when = {}
    if set(renderers) == {"d3d11", "vulkan"}:
        when["hardware_renderer"] = "1"
    elif len(renderers) == 1:
        when["renderer"] = renderers[0]
    when.update({need["key"]: need["value"] for need in option.get("needs", ())})
    return when


def _unused_note(option):
    if set(option.get("renderers", ())) == {"d3d11"}:
        return " Direct3D 11 only."
    return ""


def _values(values):
    """A set, defaults or when object: each value is JSON text."""
    return "{ " + ", ".join(
        f"{json.dumps('settings/' + key)}: {json.dumps(json.dumps(value, ensure_ascii=False), ensure_ascii=False)}"
        for key, value in values.items()) + " }"


def _manifest_option(option, defaults):
    text = lambda value: json.dumps(value, ensure_ascii=False)
    when = _when(option)
    needs = " ".join(need["reason"] for need in option.get("needs", ()))
    lines = [
        "    {",
        f'      "id": {text(option["key"])}, "label": {text(option["label"])}, '
        f'"group": {text(option["tab"])},',
        f'      "help": {text(option["help"] + (" " + needs if needs else "") + _unused_note(option))},',
        '      "choices": [',
    ]
    choices = []
    for value, label in option["choices"]:
        written = {option["key"]: value}
        if option["key"] == "renderer":
            written["hardware_renderer"] = "0" if value == "cpu" else "1"
        choices.append(f'        {{ "label": {text(label)}, "set": {_values(written)} }}')
    lines += [",\n".join(choices), "      ],"]
    shown = {option["key"]: option["default"]}
    if option["key"] == "renderer":
        shown["hardware_renderer"] = "1"
    shown.update({key: defaults[key] for key in when})
    lines.append(f'      "defaults": {_values(shown)}' + ("," if when else ""))
    if when:
        lines.append(f'      "when": {_values(when)}')
    lines.append("    }")
    return "\n".join(lines)


def _manifest_presets(table):
    """The presets as a setting that writes several others. RecompLauncher shows
    the first choice whose values are all in the file, so the last one, which
    writes nothing, stands for any other mix."""
    text = lambda value: json.dumps(value, ensure_ascii=False)
    presets = table["presets"]
    first = next(option for option in table["options"] if option["key"] == presets["options"][0])
    options = {option["key"]: option["default"] for option in table["options"]}
    when = _when(first)
    choices = [f'        {{ "label": {text(label)}, "set": {_values(dict(zip(presets["options"], values)))} }}'
               for label, values in presets["choices"]]
    choices.append(f'        {{ "label": {text(presets["custom"])}, "set": {{}} }}')
    shown = {key: options[key] for key in presets["options"]}
    shown.update({key: "1" for key in when})
    return "\n".join([
        "    {",
        f'      "id": {text(presets["key"])}, "label": {text(presets["label"])}, '
        f'"group": {text(presets["tab"])},',
        f'      "help": {text(presets["help"])},',
        '      "choices": [',
        ",\n".join(choices),
        "      ],",
        f'      "defaults": {_values(shown)},',
        f'      "when": {_values(when)}',
        "    }",
    ])


def _manifest_bindings(table, kind):
    text = lambda value: json.dumps(value, ensure_ascii=False)
    keyboard = kind == "keyboard"
    prefix, field = ("key_", "keys") if keyboard else ("pad_", "pad")
    controls = [control for control in table["controls"] if field in control]
    actions = ",\n".join(
        f'          {{ "label": {text(control["label"] + ": " + control["action"])}, '
        f'"key": {text("settings/" + prefix + control["name"])}'
        + ("" if keyboard else ', "pad": true') + " }"
        for control in controls)
    defaults = ",\n".join(
        f'        {text("settings/" + prefix + control["name"])}: {text(json.dumps(control[field]))}'
        for control in controls)
    label = "Keyboard and mouse" if keyboard else "Controller"
    return "\n".join([
        "    {",
        f'      "id": "{kind}", "label": "{label}", "group": "Keys & buttons",',
        f'      "help": {text(BINDINGS_HELP[kind])},',
        '      "bindings": {',
        f'        "separator": "|", "max": {4 if keyboard else 1},',
        '        "actions": [',
        actions,
        "        ]",
        "      },",
        '      "defaults": {',
        defaults,
        "      }",
        "    }",
    ])


def manifest_text(table, current):
    """The manifest with its settings, groups and new file's version from the table."""
    defaults = {option["key"]: option["default"] for option in table["options"]}
    defaults["hardware_renderer"] = "1"
    entries = []
    for tab in table["tabs"]:
        if tab["name"] == "Keys & buttons":
            entries += [_manifest_bindings(table, kind) for kind in ("keyboard", "controller")]
        if tab["name"] == table["presets"]["tab"]:
            entries.append(_manifest_presets(table))
        entries += [_manifest_option(option, defaults) for option in table["options"]
                    if option["tab"] == tab["name"] and not option.get("launcher_only")]
    groups = ", ".join('{ "id": %s, "advanced": true }' % json.dumps(tab["name"])
                       for tab in table["tabs"] if tab.get("advanced"))
    start = current.index('  "groups": [')
    # The bindings have "actions" too, but deeper.
    end = current.index('\n  "actions": [\n', start) + 1
    made = (f'  "groups": [{groups}],\n  "settings": [\n' + ",\n".join(entries) + "\n  ],\n")
    result = current[:start] + made + current[end:]
    old = json.loads(current)["config"][0]["new"]["version"]
    return result.replace(f'"new": {{ "version": "{old}"', f'"new": {{ "version": "{table["version"]}"', 1)


def update_manifest(path=MANIFEST, table=None, check=False):
    path = Path(path)
    raw = path.read_bytes().decode("utf-8")
    newline = "\r\n" if "\r\n" in raw else "\n"
    current = raw.replace("\r\n", "\n")
    wanted = manifest_text(table or load(), current)
    json.loads(wanted)
    if wanted != current and not check:
        path.write_bytes(wanted.replace("\n", newline).encode("utf-8"))
    return wanted != current


# ---- the menu's header --------------------------------------------------------

def _c(value):
    """A C string literal in UTF-8, whatever the compiler's code page."""
    if value is None:
        return "0"
    out = []
    for byte in value.encode("utf-8"):
        char = chr(byte)
        out.append(char if 32 <= byte < 127 and char not in '"\\?' else f"\\{byte:03o}")
    return '"' + "".join(out) + '"'


def squash(name):
    """A key or button name as it is compared: RecompLauncher's, the launcher's
    and the framework's spellings differ in case, spaces and dashes."""
    return "".join(ch for ch in name.lower() if ch not in " -_")


def display_key(key):
    """How a key of the table is shown and saved."""
    if "show" in key:
        return key["show"]
    name = key["name"]
    if len(name) == 1 or name[0] == "f" and name[1:].isdigit():
        return name.upper()
    return name[0].upper() + name[1:]


def _presets_text(table, tabs, options):
    """The presets' rows, and the MenuPresets of the table."""
    presets = table["presets"]
    keys = [option["key"] for option in options]
    used = [options[keys.index(key)] for key in presets["options"]]
    # The limits of menu_table.h.
    assert len(used) == 3 and len(presets["choices"]) <= 8
    rows = [[[value for value, _ in option["choices"]].index(value)
             for option, value in zip(used, values, strict=True)]
            for _, values in presets["choices"]]
    defaults = [option["default"] for option in used]
    default = [values for _, values in presets["choices"]].index(defaults)
    out = ["static const MenuPreset s_presets[] = {"]
    out += [f"    {{ {_c(label)}, {{ {', '.join(map(str, row))} }} }},"
            for (label, _), row in zip(presets["choices"], rows)]
    out.append("};")
    return out, (
        f"    {{ {_c(presets['label'])}, {_c(presets['help'])},\n"
        f"      {_c(presets['custom'])}, {tabs.index(presets['tab'])}, "
        f"{{ {', '.join(str(keys.index(key)) for key in presets['options'])} }}, "
        f"s_presets, {len(rows)}, {default} }},")


def header_text(table):
    """The menu's table as C, for the types of src/menu/menu_table.h."""
    options = [option for option in table["options"] if not option.get("launcher_only")]
    tabs = [tab["name"] for tab in table["tabs"]]
    # The limits of menu_table.h.
    assert len(options) <= 48 and len(tabs) <= 8 and len(table["controls"]) <= 32
    out = ["/* Made by tools/options.py from src/menu/options.json; do not edit. */", ""]
    for index, option in enumerate(options):
        out.append(f"static const MenuChoice s_choices_{index}[] = {{")
        out += [f"    {{ {_c(value)}, {_c(label)} }}," for value, label in option["choices"]]
        out.append("};")
        if option.get("needs"):
            out.append(f"static const MenuNeed s_needs_{index}[] = {{")
            out += [f"    {{ {_c(need['key'])}, {_c(need['value'])}, {_c(need['reason'])} }},"
                    for need in option["needs"]]
            out.append("};")
    out.append("static const MenuOption s_options[] = {")
    for index, option in enumerate(options):
        used = option.get("renderers", RENDERERS)
        reasons = option.get("unused", {})
        needs = option.get("needs", ())
        restart = option.get("restart_values", ())
        assert len(restart) <= 1
        out.append(
            f"    {{ {_c(option['key'])}, {_c(option['label'])}, {_c(option['help'])},\n"
            f"      {tabs.index(option['tab'])}, s_choices_{index}, {len(option['choices'])}, "
            f"{[value for value, _ in option['choices']].index(option['default'])}, "
            f"{int(option['applies'] == 'restart')}, {_c(restart[0]) if restart else '0'},\n"
            f"      {{ " + ", ".join(_c(None if name in used else reasons[name]) for name in RENDERERS)
            + f" }}, {f's_needs_{index}' if needs else '0'}, {len(needs)} }},")

    def rows(kind, name, items):
        out.extend(["};", f"static const {kind} {name}[] = {{"])
        out.extend(f"    {{ {', '.join(str(field) for field in item)} }}," for item in items)

    rows("MenuTab", "s_tabs", ((_c(tab["name"]), _c(tab.get("note", ""))) for tab in table["tabs"]))
    rows("MenuControl", "s_controls", (
        (_c(c["name"]), _c(c["label"]), _c(c["action"]), _c(c["keys"]), _c(c.get("pad")))
        for c in table["controls"]))
    rows("MenuKey", "s_keys", (
        (_c(key["name"]), _c(display_key(key)), key["vk"], _c(" ".join(key.get("also", ()))))
        for key in table["keys"]))
    rows("MenuPad", "s_pads", (
        (_c(pad["name"]), _c(pad["source"]), _c(" ".join(pad.get("also", ()))))
        for pad in table["pads"]))
    preset_rows, presets = _presets_text(table, tabs, options)
    out += ["};", *preset_rows, "const MenuTable g_menu_table = {",
            f"    {table['version']}, s_tabs, {len(tabs)}, {tabs.index('Keys & buttons')}, "
            f"{tabs.index('Game')},", presets,
            f"    s_options, {len(options)}, s_controls, {len(table['controls'])},",
            f"    s_keys, {len(table['keys'])}, s_pads, {len(table['pads'])}", "};", ""]
    return "\n".join(out)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--manifest", action="store_true", help="update recomplauncher.json")
    parser.add_argument("--check", action="store_true",
                        help="fail if recomplauncher.json does not match the table")
    parser.add_argument("--header", metavar="FILE", type=Path, help="write the menu's C table")
    args = parser.parse_args(argv)
    if not (args.manifest or args.check or args.header):
        parser.error("nothing to do")
    if args.manifest and update_manifest():
        print("Updated recomplauncher.json")
    if args.check and update_manifest(check=True):
        print("recomplauncher.json does not match src/menu/options.json; run "
              "python tools/options.py --manifest", file=sys.stderr)
        return 1
    if args.header:
        args.header.parent.mkdir(parents=True, exist_ok=True)
        args.header.write_text(header_text(load()), encoding="ascii", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
