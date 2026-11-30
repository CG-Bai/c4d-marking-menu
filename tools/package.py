"""Copy only the plugin binary, resources, and user documentation into a ZIP."""
from pathlib import Path
import hashlib
import json
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.14.1"
OUTPUT = ROOT / f"dist/C4D-Marking-Menu-2023-2026-v{VERSION}"
RELEASES = {2023: ("2023.0.1", 2022901), 2024: ("2024.0.2", 2023904),
            2025: ("2025.0.1", 2025000), 2026: ("2026.0.0", 2026000)}

releases = []
for year, (minimum, abi) in RELEASES.items():
    built = ROOT / ("build/windows2026/bin/Release/plugins/c4d_marking_menu/c4d_marking_menu.xdl64" if year == 2026
                    else f"build/windows{year}/sdk/plugins/c4d_marking_menu/c4d_marking_menu.xdl64")
    if not built.is_file():
        raise SystemExit(f"Build the {year} Release plugin first.")
    plugin = OUTPUT / str(year) / "c4d_marking_menu"
    plugin.mkdir(parents=True, exist_ok=True)
    shutil.copy2(built, plugin / built.name)
    shutil.copytree(ROOT / "plugins/c4d_marking_menu/res", plugin / "res", dirs_exist_ok=True)
    releases.append({"cinema4d": year, "minimumVersion": minimum, "sdkAbi": abi,
                     "compatibleCinema4d": [2026, 2027] if year == 2026 else [year],
                     "binary": f"{year}/c4d_marking_menu/{built.name}",
                     "sha256": hashlib.sha256(built.read_bytes()).hexdigest()})
shutil.copy2(ROOT / "README.md", OUTPUT / "README.md")
shutil.copytree(ROOT / "docs", OUTPUT / "docs", dirs_exist_ok=True)
defaults = ROOT / "build/default-v0.8.2.c4dmenu"
if not defaults.is_file() or "PASSED" not in (ROOT / "build/capture-v0.8.2-check.txt").read_text(encoding="utf-8"):
    raise SystemExit("Capture and verify the current default configuration first.")
shutil.copy2(defaults, OUTPUT / "Default-Configuration.c4dmenu")
manifest = {"name": "C4D Marking Menu", "version": VERSION, "platform": "Windows x64",
            "releases": releases, "configurationSchema": 11,
            "defaultConfigurationSha256": hashlib.sha256(defaults.read_bytes()).hexdigest()}
(OUTPUT / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
archive = OUTPUT.parent / (OUTPUT.name + ".zip")
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
    for path in sorted(OUTPUT.rglob("*")):
        if path.is_file():
            z.write(path, path.relative_to(OUTPUT))
print(f"Package: {archive}")
print(json.dumps(releases, indent=2))
