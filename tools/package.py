"""Package release archives (Windows installer EXE + 2023-2027 binary ZIP)."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import zipfile
from build import ROOT, read_plugin_metadata
from build_installer import build_installer

parser = argparse.ArgumentParser()
parser.add_argument("--skip-installer", action="store_true")
args = parser.parse_args()

meta = read_plugin_metadata()
VERSION = meta["version"]
PACKAGE_STEM = f"C4D-Marking-Menu-2023-2027-v{VERSION}"
DIST = ROOT / "dist"
OUTPUT = DIST / PACKAGE_STEM

# 2026 SDK ABI (2026000) is officially compatible with both Cinema 4D 2026 and 2027.
RELEASES = [
    {"year": 2023, "folder": "2023", "minimum": "2023.0.1", "abi": 2022901, "compatible": [2023]},
    {"year": 2024, "folder": "2024", "minimum": "2024.0.2", "abi": 2023904, "compatible": [2024]},
    {"year": 2025, "folder": "2025", "minimum": "2025.0.1", "abi": 2025000, "compatible": [2025]},
    {"year": 2026, "folder": "2026-2027", "minimum": "2026.0.0", "abi": 2026000, "compatible": [2026, 2027]},
]

DIST.mkdir(parents=True, exist_ok=True)
if OUTPUT.exists():
    shutil.rmtree(OUTPUT)

releases = []
for item in RELEASES:
    year = item["year"]
    folder = item["folder"]
    built = ROOT / (
        "build/windows2026/bin/Release/plugins/c4d_marking_menu/c4d_marking_menu.xdl64"
        if year == 2026
        else f"build/windows{year}/sdk/plugins/c4d_marking_menu/c4d_marking_menu.xdl64"
    )
    if not built.is_file():
        raise SystemExit(f"Build the {year} Release plugin first.")
    plugin = OUTPUT / folder / "c4d_marking_menu"
    plugin.mkdir(parents=True, exist_ok=True)
    shutil.copy2(built, plugin / built.name)
    shutil.copytree(ROOT / "plugins/c4d_marking_menu/res", plugin / "res")
    releases.append({
        "folder": folder,
        "builtWithSdk": year,
        "minimumVersion": item["minimum"],
        "sdkAbi": item["abi"],
        "compatibleCinema4d": item["compatible"],
        "binary": f"{folder}/c4d_marking_menu/{built.name}",
        "sha256": hashlib.sha256(built.read_bytes()).hexdigest(),
    })

shutil.copy2(ROOT / "README.md", OUTPUT / "README.md")
if (ROOT / "README_EN.md").is_file():
    shutil.copy2(ROOT / "README_EN.md", OUTPUT / "README_EN.md")
shutil.copytree(ROOT / "docs", OUTPUT / "docs")
defaults = ROOT / "assets/default-configuration.c4dmenu"
if not defaults.is_file():
    raise SystemExit("Tracked default configuration asset assets/default-configuration.c4dmenu is missing.")
shutil.copy2(defaults, OUTPUT / "Default-Configuration.c4dmenu")

installer_exe_dest = None
installer_sha256 = None
if not args.skip_installer:
    built_exe = build_installer(verify=True)
    installer_exe_dest = DIST / f"{PACKAGE_STEM}-Setup.exe"
    shutil.copy2(built_exe, installer_exe_dest)
    installer_sha256 = hashlib.sha256(installer_exe_dest.read_bytes()).hexdigest()

manifest = {
    "name": "C4D Marking Menu",
    "version": VERSION,
    "license": "GPL-3.0-or-later",
    "pluginIds": {
        "settings": meta["settings_id"],
        "sceneHook": meta["scene_hook_id"],
        "dispatcher": meta["dispatcher_id"],
    },
    "platform": "Windows x64",
    "supportedCinema4d": [2023, 2024, 2025, 2026, 2027],
    "releases": releases,
    "configurationSchema": meta["schema"],
    "defaultConfigurationSha256": hashlib.sha256(defaults.read_bytes()).hexdigest(),
}
if installer_exe_dest is not None:
    manifest["installer"] = {
        "file": installer_exe_dest.name,
        "sha256": installer_sha256,
    }
(OUTPUT / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")

binary_archive = DIST / f"{PACKAGE_STEM}.zip"
with zipfile.ZipFile(binary_archive, "w", zipfile.ZIP_DEFLATED) as z:
    for path in sorted(OUTPUT.rglob("*")):
        if path.is_file():
            z.write(path, path.relative_to(OUTPUT))

if installer_exe_dest is not None:
    print(f"Installer EXE:  {installer_exe_dest}")
print(f"Binary package: {binary_archive}")
print(json.dumps(manifest, indent=2))
