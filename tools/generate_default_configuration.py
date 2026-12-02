"""Embed a saved .c4dmenu / JSON configuration as portable C++ factory defaults."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def parse_c4dmenu(data: bytes):
    """Parse a Cinema 4D HyperFile (.c4dmenu) exported by ExportConfiguration()."""
    if data[:8] != b"QC4DMMCF":
        raise ValueError("Invalid .c4dmenu header (expected QC4DMMCF)")
    pos = 13  # 8-byte magic + 4-byte C4D version + 1-byte header flag

    def read_byte():
        nonlocal pos
        b = data[pos]
        pos += 1
        return b

    def read_int32():
        nonlocal pos
        tag = read_byte()
        if tag != 0x0F:
            raise ValueError(f"Expected INT32 tag 0x0f at {pos - 1}, got 0x{tag:02x}")
        v = struct.unpack_from(">i", data, pos)[0]
        pos += 4
        return v

    def read_vector():
        nonlocal pos
        tag = read_byte()
        if tag in (0x17, 0x19):
            v = list(struct.unpack_from(">ddd", data, pos))
            pos += 24
            return v
        raise ValueError(f"Unexpected VECTOR tag 0x{tag:02x} at {pos - 1}")

    def read_string():
        nonlocal pos
        tag = read_byte()
        if tag != 0x82:
            raise ValueError(f"Expected STRING tag 0x82 at {pos - 1}, got 0x{tag:02x}")
        byte_len = struct.unpack_from(">i", data, pos)[0]
        pos += 4
        raw = data[pos : pos + byte_len]
        pos += byte_len
        return raw.decode("utf-16-be")

    def read_container():
        nonlocal pos
        tag = read_byte()
        if tag != 0x01:
            raise ValueError(f"Expected START tag 0x01 at {pos - 1}, got 0x{tag:02x}")
        chunk_id, _level = struct.unpack_from(">ii", data, pos)
        pos += 8
        if chunk_id != 0x84:
            raise ValueError(f"Unexpected container chunk id 0x{chunk_id:x}")
        _bc_id = read_int32()
        items = []
        while True:
            if data[pos] == 0x02:  # STOP
                pos += 1
                break
            key = read_int32()
            dtype = read_int32()
            if dtype == 15:  # DA_LONG (Int32 / Bool)
                items.append([key, "int", read_int32()])
            elif dtype == 23:  # DA_VECTOR
                items.append([key, "vector", read_vector()])
            elif dtype == 130:  # DA_STRING
                items.append([key, "string", read_string()])
            elif dtype == 132:  # DA_CONTAINER
                items.append([key, "container", read_container()])
            else:
                raise ValueError(f"Unsupported HyperFile data type {dtype} at {pos}")
        return items

    file_version = read_int32()
    if file_version != 1:
        raise ValueError(f"Unsupported .c4dmenu file version: {file_version}")
    root = read_container()
    if pos != len(data):
        raise ValueError(f"Trailing bytes in .c4dmenu: parsed {pos} of {len(data)}")
    return root


def validate_profile(rows):
    values = {key: (kind, value) for key, kind, value in rows}
    count = values[2][1]
    assert 0 <= count <= 32, f"Invalid extra button count: {count}"
    assert all(values[100 + i][0] == "container" for i in range(8))
    assert all(values[200 + i][0] == "container" for i in range(count))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", default="assets/default-configuration.json")
    parser.add_argument("--from-c4dmenu", help="Optional .c4dmenu file to decode and write into --source first.")
    args = parser.parse_args()

    source = ROOT / args.source
    if args.from_c4dmenu:
        c4dmenu_path = ROOT / args.from_c4dmenu
        settings_tree = parse_c4dmenu(c4dmenu_path.read_bytes())
        source.write_text(json.dumps({"settings": settings_tree}, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    captured = json.loads(source.read_text(encoding="utf-8"))
    data = {key: (kind, value) for key, kind, value in captured["settings"]}
    schema = data[1][1]

    if schema == 12:
        unified = captured["settings"]
        root = {key: (kind, value) for key, kind, value in unified}
        set_count = root[21][1]
        assert 1 <= set_count <= 16, f"Invalid shortcut set count: {set_count}"
        for idx in range(set_count):
            kind, set_rows = root[1000 + idx]
            assert kind == "container"
            set_map = {k: (t, v) for k, t, v in set_rows}
            for mode in range(4):
                mkind, mrows = set_map[100 + mode]
                assert mkind == "container"
                validate_profile(mrows)
        sub_count = root[20][1]
        assert 0 <= sub_count <= 64
        pri_count = root[22][1]
        assert 0 <= pri_count <= 64
        for idx in range(pri_count):
            kind, pri_rows = root[2000 + idx]
            assert kind == "container"
            pri_map = {k: (t, v) for k, t, v in pri_rows}
            pkind, prows = pri_map[10]
            assert pkind == "container"
            validate_profile(prows)
        summary = f"{set_count} shortcut set(s), {pri_count} primary preset(s), {sub_count} submenu preset(s)"
    elif schema == 10:
        unified = captured["settings"]
        root = {key: (kind, value) for key, kind, value in unified}
        for profile in range(3):
            kind, rows = root[100 + profile]
            assert kind == "container"
            validate_profile(rows)
        assert 0 <= root[20][1] <= 64
        summary = f"3 shortcut menus, {root[20][1]} saved group(s)"
    elif schema in (7, 8, 9):
        assert all(data[100 + mode][1] == data[103][1] for mode in range(4))
        unified = [[1, "int", 10]] + [
            [key, kind, value] for key, (kind, value) in data.items() if 2 <= key <= 9 or key == 20 or key >= 500
        ]
        unified += data[103][1]
        root = {key: (kind, value) for key, kind, value in unified}
        for profile in range(3):
            kind, rows = root[100 + profile]
            assert kind == "container"
            validate_profile(rows)
        assert 0 <= root[20][1] <= 64
        summary = f"3 shortcut menus, {root[20][1]} saved group(s)"
    else:
        raise ValueError(f"Unsupported captured configuration format: {schema}")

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
        definitions.append(
            f"inline BaseContainer {name}()\n{{\n    BaseContainer bc;\n" + "\n".join(setters) + "\n    return bc;\n}\n"
        )
        return name

    entry = container(unified)
    header = "// Generated from the user's saved configuration; regenerate with tools/generate_default_configuration.py.\n"
    header += "// Capture SHA256: " + hashlib.sha256(source.read_bytes()).hexdigest() + "\n"
    header += "#ifndef MARKING_DEFAULT_CONFIGURATION_H\n#define MARKING_DEFAULT_CONFIGURATION_H\nnamespace marking\n{\nusing namespace cinema;\n"
    header += "\n".join(definitions) + f"\ninline BaseContainer BuiltInConfiguration() {{ return {entry}(); }}\n}}\n#endif\n"
    target = ROOT / "plugins/c4d_marking_menu/source/default_configuration_generated.h"
    target.write_text(header, encoding="utf-8")
    print(f"Embedded schema {schema}: {summary}, {len(definitions)} deduplicated containers -> {target.name}")


if __name__ == "__main__":
    main()
