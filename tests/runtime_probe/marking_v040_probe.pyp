"""Temporary read-only native menu and font probe; never shipped in the ZIP."""
import json
from pathlib import Path
import re
import c4d

WORKSPACE = Path(r"D:\Codex\Cinema 4D Shortcut Key")


def inspect_runtime():
    result = {"version": c4d.GetC4DVersion(), "fonts": {}, "commands": {}}
    source = (WORKSPACE / "plugins/c4d_marking_menu/source/native_menu_presets_generated.h").read_text(encoding="utf-8")
    ids = set()
    for values in re.findall(r"kNativeMenuCommands\d+\[\] = \{([^}]+)\}", source):
        ids.update(map(int, values.split(",")))
    for command in sorted(ids):
        result["commands"][str(command)] = c4d.GetCommandName(command)
    for explicit in (False, True):
        for size in (13, 28):
            key = f"{'explicit' if explicit else 'default'}_{size}"
            try:
                measure = c4d.bitmaps.GeClipMap()
                measure.Init(1, 1, 32)
                measure.BeginDraw()
                font = None
                if explicit:
                    font = c4d.bitmaps.GeClipMap.GetDefaultFont(c4d.GE_FONT_DEFAULT_SYSTEM)
                    c4d.bitmaps.GeClipMap.SetFontSize(font, c4d.GE_FONT_SIZE_INTERNAL, float(size))
                measure.SetFont(font, float(size))
                result["fonts"][key] = {"height": measure.TextHeight(), "width": measure.TextWidth("Aa Font Preview")}
                measure.EndDraw()
            except Exception as error:
                result["fonts"][key] = {"error": str(error)}
    (WORKSPACE / "build/runtime_v0.4.0.json").write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")


class Probe(c4d.plugins.MessageData):
    def __init__(self):
        self.done = False

    def GetTimer(self):
        return 0 if self.done else 1500

    def CoreMessage(self, message, container):
        if message == c4d.MSG_TIMER and not self.done:
            self.done = True
            inspect_runtime()
        return True


if __name__ == "__main__":
    c4d.plugins.RegisterMessagePlugin(1000004, "Marking Menu Temporary Validation", 0, Probe())
