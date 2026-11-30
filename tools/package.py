"""Copy only the plugin binary, resources, default config, and user documentation into a clean ZIP."""
from pathlib import Path
import hashlib
import json
import shutil
import zipfile
from build import ROOT, read_plugin_metadata

meta = read_plugin_metadata()
VERSION = meta["version"]
OUTPUT = ROOT / f"dist/C4D-Marking-Menu-2023-2026-v{VERSION}"
RELEASES = {
    2023: ("2023.0.1", 2022901),
    2024: ("2024.0.2", 2023904),
    2025: ("2025.0.1", 2025000),
    2026: ("2026.0.0", 2026000),
}

if OUTPUT.exists():
    shutil.rmtree(OUTPUT)

releases = []
for year, (minimum, abi) in RELEASES.items():
    built = ROOT / (
        "build/windows2026/bin/Release/plugins/c4d_marking_menu/c4d_marking_menu.xdl64"
        if year == 2026
        else f"build/windows{year}/sdk/plugins/c4d_marking_menu/c4d_marking_menu.xdl64"
    )
    if not built.is_file():
        raise SystemExit(f"Build the {year} Release plugin first.")
    plugin = OUTPUT / str(year) / "c4d_marking_menu"
    plugin.mkdir(parents=True, exist_ok=True)
    shutil.copy2(built, plugin / built.name)
    shutil.copytree(ROOT / "plugins/c4d_marking_menu/res", plugin / "res")
    releases.append({
        "cinema4d": year,
        "minimumVersion": minimum,
        "sdkAbi": abi,
        "compatibleCinema4d": [2026, 2027] if year == 2026 else [year],
        "binary": f"{year}/c4d_marking_menu/{built.name}",
        "sha256": hashlib.sha256(built.read_bytes()).hexdigest(),
    })

shutil.copy2(ROOT / "README.md", OUTPUT / "README.md")
shutil.copytree(ROOT / "docs", OUTPUT / "docs")
defaults = ROOT / "assets/default-configuration.c4dmenu"
if not defaults.is_file():
    raise SystemExit("Tracked default configuration asset assets/default-configuration.c4dmenu is missing.")
shutil.copy2(defaults, OUTPUT / "Default-Configuration.c4dmenu")

manifest = {
    "name": "C4D Marking Menu",
    "version": VERSION,
    "pluginId": meta["settings_id"],
    "platform": "Windows x64",
    "releases": releases,
    "configurationSchema": meta["schema"],
    "defaultConfigurationSha256": hashlib.sha256(defaults.read_bytes()).hexdigest(),
}
(OUTPUT / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")

archive = OUTPUT.parent / (OUTPUT.name + ".zip")
if archive.exists():
    archive.unlink()
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
    for path in sorted(OUTPUT.rglob("*")):
        if path.is_file():
            z.write(path, path.relative_to(OUTPUT))

print(f"Package: {archive}")
print(json.dumps(manifest, indent=2))
