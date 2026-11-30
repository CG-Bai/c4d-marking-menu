"""Generate command IDs and short bilingual titles from local official C4D menus."""
from pathlib import Path
import json
import re
import zipfile
from generate_command_names import titles

ROOT = Path(__file__).resolve().parents[1]
RESOURCE = Path(r"C:\Program Files\Maxon Cinema 4D 2026\resource.zip")
CATEGORIES = [
    (-8, "IDS_SUBMENU_SPLINE"), (-9, "IDS_MENU_OBJECT"),
    (-10, "IDS_EDITOR_NURBS"), (-11, "IDS_EDITOR_DEFORMATION"), (-7, "IDS_MENU_FIELD"),
    (-12, "IDS_EDITOR_SCENE"), (-13, "IDS_MENU_CAMERA"), (-14, "IDS_MENU_LIGHT"),
    (-15, "IDS_MENU_MATERIAL"), (-16, "IDS_MENU_XREF"), (-17, "IDS_MENU_TAG"),
    (-18, "IDS_ANIMATIONTAGS"), (-19, "IDS_SIMULATIONTAGS"), (-20, "IDS_CAMERATAGS"),
    (-21, "IDS_HAIRTAGS"), (-22, "IDS_TEXTURINGTAGS"), (-23, "IDS_MODELINGTAGS"),
    (-24, "IDS_MOGRAPHTAGS"), (-25, "IDS_GENERALTAGS"), (-26, "IDS_SCRIPTTAG"),
    (-27, "IDS_RENDERTAGS"), (-28, "IDS_RIGGINGTAGS"),
    (-29, "IDS_XPBDSIMULATIONTAGS"), (-30, "IDS_PHOENIXTAGS"),
    (-31, "IDS_EDITOR_SELECTION_TOOLS"), (-32, "IDS_VIEWWINDOW_DISPLAY"),
    (-33, "IDS_MENU_EFFECTOR"), (-34, "IDS_EDITOR_TOOLS"),
    (-35, "IDS_MENU_MESH"), (-36, "IDS_MENU_MOGRAPH"),
]
TITLE_OVERRIDES = {
    "IDS_VIEWWINDOW_DISPLAY": ("视图着色", "Shading"),
    "IDS_MENU_MESH": ("网格建模", "Mesh Modeling"),
}


def uncomment(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def symbols(text):
    result = {}
    for body in re.findall(r"enum\s*(?:\w+)?\s*\{(.*?)\}", uncomment(text), re.S):
        value = -1
        for item in body.split(","):
            m = re.fullmatch(r"\s*(\w+)\s*(?:=\s*(.*))?\s*", item)
            if not m:
                continue
            name, expression = m.groups()
            if expression:
                try:
                    value = int(expression.strip(), 0)
                except ValueError:
                    value = result.get(expression.strip())
            elif value is not None:
                value += 1
            if value is not None:
                result[name] = value
    for name, value in re.findall(r"^\s*#define\s+(\w+)\s+(\d+)\b", text, re.M):
        result[name] = int(value)
    return result


def submenu(text, name):
    match = re.search(r"SUBMENU\s+" + name + r"\s*\{", text)
    if not match:
        raise ValueError(name)
    start = match.end()
    depth = 1
    for end in range(start, len(text)):
        depth += (text[end] == "{") - (text[end] == "}")
        if depth == 0:
            return text[start:end]
    raise ValueError("Unclosed menu")


def main():
    aliases = {}
    unresolved = set()
    with zipfile.ZipFile(RESOURCE) as z:
        table = symbols(z.read("modules/c4d_base/c4d_symbols.h").decode("utf-8-sig"))
        table.update(symbols((ROOT / ".sdk/2026/frameworks/cinema.framework/source/ge_prepass.h").read_text(encoding="utf-8-sig")))
        editor = uncomment(z.read("modules/c4d_base/menus/c4d_m_editor.res").decode("utf-8-sig"))
        viewport = uncomment(z.read("modules/c4d_base/menus/c4d_m_viewwindow.res").decode("utf-8-sig"))
        translations = {"en": {}, "zh": {}}
        descriptions = {"en": {}, "zh": {}}
        for name in sorted(z.namelist()):
            language = "en" if "/strings_en-US/" in name else "zh" if "/strings_zh-CN/" in name else None
            if language is None or not name.endswith(".str"):
                continue
            values = titles(z.read(name))
            if "/description/" not in name:
                translations[language].update(values)
            else:
                stem = Path(name).stem.casefold()
                for key, title in values.items():
                    if key.casefold() == stem and key in table:
                        descriptions[language][table[key]] = title
        data = []
        all_commands = set()
        for action, key in CATEGORIES:
            commands = []
            resource = viewport if key == "IDS_VIEWWINDOW_DISPLAY" else editor
            for command in re.findall(r"\b(PLUGIN_CMD_\d+|IDM_\w+)\s*;", submenu(resource, key)):
                if command.startswith("PLUGIN_CMD_"):
                    value = int(command.removeprefix("PLUGIN_CMD_"))
                else:
                    if command not in table:
                        unresolved.add(command)
                        continue
                    value = table[command]
                    aliases[command] = value
                # This is the native tag chooser placeholder, not a tag type.
                if action == -17 and value == 100004788:
                    continue
                if value not in commands:
                    commands.append(value)
            zh, en = TITLE_OVERRIDES.get(key, (translations["zh"][key], translations["en"][key]))
            data.append((action, key, zh, en, commands))
            all_commands.update(commands)
        menu_titles = []
        for key in sorted(set(re.findall(r"SUBMENU\s+(\w+)\s*\{", editor + viewport))):
            if key in translations["zh"] and key in translations["en"]:
                menu_titles.append((key, translations["zh"][key], translations["en"][key]))
        command_titles = {}
        for command in all_commands:
            for key, value in table.items():
                if value == command and key in translations["en"] and key in translations["zh"]:
                    command_titles[command] = (translations["zh"][key], translations["en"][key])
                    break
            if command not in command_titles and command in descriptions["en"] and command in descriptions["zh"]:
                command_titles[command] = (descriptions["zh"][command], descriptions["en"][command])
    quote = lambda value: json.dumps(value, ensure_ascii=False)
    lines = ["// Generated short titles and IDs from the installed Cinema 4D 2026 menus.",
             "#ifndef MARKING_NATIVE_MENU_PRESETS_GENERATED_H", "#define MARKING_NATIVE_MENU_PRESETS_GENERATED_H",
             "namespace marking {",
             "struct NativeMenuPreset { int action; const char* symbol; const char* zh; const char* en; const int* commands; int count; };",
             "struct NativeCommandAlias { const char* symbol; int id; };",
             "struct NativeMenuTitle { const char* symbol; const char* zh; const char* en; };",
             "struct NativeCommandTitle { int id; const char* zh; const char* en; };"]
    for index, (_, _, _, _, commands) in enumerate(data):
        lines.append(f"inline constexpr int kNativeMenuCommands{index}[] = {{{','.join(map(str, commands))}}};")
    lines.append("inline constexpr NativeMenuPreset kNativeMenus[] = {")
    for index, (action, key, zh, en, commands) in enumerate(data):
        lines.append(f"    {{{action},{quote(key)},{quote(zh)},{quote(en)},kNativeMenuCommands{index},{len(commands)}}},")
    lines.extend(["};", "inline constexpr NativeMenuTitle kNativeMenuTitles[] = {"])
    for key, zh, en in menu_titles:
        lines.append(f"    {{{quote(key)},{quote(zh)},{quote(en)}}},")
    lines.extend(["};", "inline constexpr NativeCommandAlias kNativeCommandAliases[] = {"])
    for key, value in sorted(aliases.items()):
        lines.append(f"    {{{quote(key)},{value}}},")
    lines.extend(["};", "inline constexpr NativeCommandTitle kNativeCommandTitles[] = {"])
    for value, (zh, en) in sorted(command_titles.items()):
        lines.append(f"    {{{value},{quote(zh)},{quote(en)}}},")
    lines.extend(["};", "inline constexpr const NativeMenuPreset* NativePreset(int action)",
                  "{ for (const auto& preset:kNativeMenus) if (preset.action==action) return &preset; return nullptr; }",
                  "}", "#endif", ""])
    output = ROOT / "plugins/c4d_marking_menu/source/native_menu_presets_generated.h"
    output.write_text("\n".join(lines), encoding="utf-8")
    assert len(data) == 30
    assert Native_checks(data)
    print(f"Native submenu categories: {len(data)}; commands: {len(all_commands)}; bilingual IDs: {len(command_titles)}")
    print(json.dumps({en: len(commands) for _, _, _, en, commands in data}))
    print("Unresolved optional symbols:", sorted(unresolved))


def Native_checks(data):
    by_action = {entry[0]: entry[-1] for entry in data}
    return 12196 in by_action[-8] and 13039 in by_action[-9] and 5700 in by_action[-18] and len(by_action[-7]) == 14


if __name__ == "__main__":
    main()
