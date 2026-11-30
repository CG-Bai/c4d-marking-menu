"""Embed the captured, saved three shortcut menus as portable factory defaults."""
import hashlib
import json
import argparse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--source", default="build/current-defaults-v0.8.2.json")
args = parser.parse_args()
source = ROOT / args.source
captured = json.loads(source.read_text(encoding="utf-8"))
data = {key: (kind, value) for key, kind, value in captured["settings"]}
schema = data[1][1]
if schema == 10:
    unified = captured["settings"]
elif schema in (7, 8, 9):
    assert all(data[100 + mode][1] == data[103][1] for mode in range(4))
    unified = [[1, "int", 10]] + [[key, kind, value] for key, (kind, value) in data.items() if 2 <= key <= 9 or key == 20 or key >= 500]
    unified += data[103][1]
else:
    raise ValueError(f"Unsupported captured configuration format: {schema}")
root = {key: (kind, value) for key, kind, value in unified}
for profile in range(3):
    kind, rows = root[100 + profile]
    assert kind == "container"
    values = {key: (kind, value) for key, kind, value in rows}
    count = values[2][1]
    assert 0 <= count <= 32
    assert all(values[100 + i][0] == "container" for i in range(8))
    assert all(values[200 + i][0] == "container" for i in range(count))
assert 0 <= root[20][1] <= 64
definitions = []
known = {}


def container(items):
    identity = json.dumps(items, ensure_ascii=False, separators=(",", ":"))
    if identity in known:
        return known[identity]
    setters = []
    for key, kind, value in items:
        if kind == "container":
            expression = container(value) + "()"
            method = "SetContainer"
        elif kind == "vector":
            expression = "Vector(" + ",".join(repr(float(x)) for x in value) + ")"
            method = "SetVector"
        elif kind == "string":
            expression = "String(" + json.dumps(value, ensure_ascii=False) + ")"
            method = "SetString"
        elif kind in ("int", "bool"):
            expression = str(int(value))
            method = "SetInt32"
        else:
            raise ValueError(kind)
        setters.append(f"    bc.{method}({key},{expression});")
    name = f"DefaultContainer{len(definitions)}"
    known[identity] = name
    definitions.append(f"inline BaseContainer {name}()\n{{\n    BaseContainer bc;\n" + "\n".join(setters) + "\n    return bc;\n}\n")
    return name


entry = container(unified)
header = "// Generated from the user's saved configuration; regenerate with tools/generate_default_configuration.py.\n"
header += "// Capture SHA256: " + hashlib.sha256(source.read_bytes()).hexdigest() + "\n"
header += "#ifndef MARKING_DEFAULT_CONFIGURATION_H\n#define MARKING_DEFAULT_CONFIGURATION_H\nnamespace marking\n{\nusing namespace cinema;\n"
header += "\n".join(definitions) + f"\ninline BaseContainer BuiltInConfiguration() {{ return {entry}(); }}\n}}\n#endif\n"
target = ROOT / "plugins/c4d_marking_menu/source/default_configuration_generated.h"
target.write_text(header, encoding="utf-8")
print(f"Embedded 3 shortcut menus, {data[20][1]} saved group(s), {len(definitions)} deduplicated containers.")
