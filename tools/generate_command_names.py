"""Build a bilingual command-name lookup from this machine's C4D resources.

Only short command titles are used; SDK files and help strings are excluded.
"""
from pathlib import Path
import argparse
import json
import re
import zipfile

ROOT = Path(__file__).resolve().parents[1]
TITLE = re.compile(r'^\s*(\w+)\s+"((?:\\.|[^"\\])*)"', re.M)


def titles(data):
    result = {}
    for symbol, raw in TITLE.findall(data.decode('utf-8-sig', errors='replace')):
        value = re.sub(r'\\u([0-9a-fA-F]{4})', lambda m: chr(int(m[1], 16)), raw)
        value = re.sub(r'\\(["\\])', r'\1', value).replace('&', '').strip()
        value = value.removesuffix('...').removesuffix('…').strip()
        if value and len(value) <= 100 and '\\' not in value:
            result[symbol] = value
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--resource', default=r'C:\Program Files\Maxon Cinema 4D 2026\resource.zip')
    args = parser.parse_args()
    pairs = set()
    with zipfile.ZipFile(args.resource) as archive:
        names = set(archive.namelist())
        for name in sorted(names):
            if '/strings_en-US/' not in name or not name.endswith('command_strings.str'):
                continue
            chinese = name.replace('/strings_en-US/', '/strings_zh-CN/')
            if chinese not in names:
                continue
            en, zh = titles(archive.read(name)), titles(archive.read(chinese))
            for key in en.keys() & zh.keys():
                pairs.add((en[key], zh[key]))
    output = ROOT / 'plugins/c4d_marking_menu/source/command_names_generated.h'
    lines = ['// Generated from local Cinema 4D 2026 command titles. Do not edit.',
             '#ifndef MARKING_COMMAND_NAMES_GENERATED_H', '#define MARKING_COMMAND_NAMES_GENERATED_H',
             'namespace marking {', 'struct CommandTitle { const char* en; const char* zh; };',
             'inline constexpr CommandTitle kCommandTitles[] = {']
    for en, zh in sorted(pairs):
        lines.append(f'    {{{json.dumps(en, ensure_ascii=False)}, {json.dumps(zh, ensure_ascii=False)}}},')
    lines.extend(['};', '}', '#endif', ''])
    output.write_text('\n'.join(lines), encoding='utf-8')
    assert ('Optimize', '优化') in pairs
    print(f'Bilingual command titles: {len(pairs)}; Optimize checked.')


if __name__ == '__main__':
    main()
