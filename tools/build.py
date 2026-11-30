"""Build through Maxon's unmodified SDK CMake/ProjectTool scripts using local MSVC tools."""
from pathlib import Path
import argparse
import os
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
LEGACY_SDKS = {2023: "2023_0_1", 2024: "2024_0_2", 2025: "2025_0_1"}
VS_GENERATORS = [
    ("18", "Visual Studio 18 2026"),
    ("17", "Visual Studio 17 2022"),
    ("16", "Visual Studio 16 2019"),
]


def read_plugin_metadata():
    header = (ROOT / "plugins/c4d_marking_menu/source/plugin_ids.h").read_text(encoding="utf-8")
    version = re.search(r'kPluginVersion\s*=\s*"([^"]+)"', header)
    settings_id = re.search(r"kSettingsId\s*=\s*(\d+)", header)
    scene_hook_id = re.search(r"kSceneHookId\s*=\s*(\d+)", header)
    dispatcher_id = re.search(r"kDispatcherId\s*=\s*(\d+)", header)
    schema = re.search(r"kSchema\s*=\s*(\d+)", header)
    if not (version and settings_id and scene_hook_id and dispatcher_id and schema):
        raise SystemExit("Failed to parse plugin metadata from plugin_ids.h")
    return {
        "version": version.group(1),
        "settings_id": int(settings_id.group(1)),
        "scene_hook_id": int(scene_hook_id.group(1)),
        "dispatcher_id": int(dispatcher_id.group(1)),
        "schema": int(schema.group(1)),
    }


def vs_roots():
    roots = [
        Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Microsoft Visual Studio",
        Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio",
    ]
    return [r for r in roots if r.exists()]


def locate_cmake():
    found = shutil.which("cmake")
    if found:
        return found
    for vs in vs_roots():
        choices = sorted(vs.glob("**/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"))
        if choices:
            return str(choices[-1])
    raise SystemExit("CMake 3.20+ is required; no installed CMake was found.")


def detect_vs_generator():
    for major, generator in VS_GENERATORS:
        for vs in vs_roots():
            if (vs / major).is_dir():
                return generator
    return "Visual Studio 17 2022"


def locate_msbuild():
    for vs in vs_roots():
        choices = sorted(vs.glob("**/MSBuild/Current/Bin/MSBuild.exe"))
        if choices:
            return str(choices[-1])
    raise SystemExit("Install MSVC Build Tools first.")


def detect_platform_toolset():
    # Prefer v143 when installed for broad C4D 2023-2025 runtime compatibility;
    # otherwise fall back to installed toolsets (e.g. v145 on VS 2026).
    toolset_dirs = []
    for vs in vs_roots():
        toolset_dirs.extend(vs.glob("**/MSBuild/Microsoft/VC/*/Platforms/x64/PlatformToolsets/v14*"))
    available = {p.name for p in toolset_dirs if p.is_dir()}
    for preferred in ("v143", "v145", "v142"):
        if preferred in available:
            return preferred
    return sorted(available)[-1] if available else ""


def environment():
    # MSBuild/.NET rejects environments containing both PATH and Path.
    env = {k: v for k, v in os.environ.items() if k.upper() != "PATH"}
    env["Path"] = os.environ.get("PATH", "")
    env["VSLANG"] = "1033"
    return env


def run(args):
    subprocess.run(args, cwd=ROOT, env=environment(), check=True)


def clean_copytree(src: Path, dst: Path):
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(src, dst)


def legacy_build(args):
    sdk = ROOT / ".sdk" / ("extended-" + LEGACY_SDKS[args.year])
    tool = sdk / "tools/projecttool/kernel_app_64bit.exe"
    stage = ROOT / "build" / f"windows{args.year}" / "sdk"
    if not tool.is_file():
        raise SystemExit(f"Extract the official extended {LEGACY_SDKS[args.year]} SDK into {sdk}.")
    # Keep the official framework sources unchanged. Each release has its own
    # generated files and libraries, so no artifacts leak between ABI versions.
    if not (stage / "frameworks").exists():
        shutil.copytree(sdk / "frameworks", stage / "frameworks")
    clean_copytree(ROOT / "plugins/c4d_marking_menu/source", stage / "plugins/c4d_marking_menu/source")
    clean_copytree(ROOT / "plugins/c4d_marking_menu/res", stage / "plugins/c4d_marking_menu/res")
    project = stage / "plugins/c4d_marking_menu/project"
    project.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "plugins/c4d_marking_menu/project/projectdefinition.txt", project / "projectdefinition.txt")
    solution = stage / "plugins/project"
    solution.mkdir(parents=True, exist_ok=True)
    (solution / "projectdefinition.txt").write_text(
        "Platform=Win64\nType=Solution\nSolution=plugins/c4d_marking_menu\n",
        encoding="utf-8",
    )
    (stage / "Directory.Build.targets").write_text(
        '<Project><ItemDefinitionGroup Condition="\'$(Configuration)\'==\'Release\'">'
        "<ClCompile><DebugInformationFormat>None</DebugInformationFormat></ClCompile>"
        "<Link><GenerateDebugInformation>false</GenerateDebugInformation></Link>"
        "</ItemDefinitionGroup></Project>\n",
        encoding="utf-8",
    )
    if not args.build_only:
        subprocess.run(
            [str(tool), f"g_updateproject={stage}", "g_disableConsoleOutput=true"],
            cwd=tool.parent,
            env=environment(),
            check=True,
        )
    if args.configure_only:
        return
    toolset = args.toolset or detect_platform_toolset()
    command = [
        locate_msbuild(),
        str(solution / "plugins.sln"),
        "/p:Configuration=Release",
        "/p:Platform=x64",
        "/p:PreferredToolArchitecture=x64",
        "/p:BuildInParallel=false" if args.jobs <= 1 else f"/m:{args.jobs}",
        "/nodeReuse:false",
        "/verbosity:quiet",
        "/nologo",
        "/fileLogger",
        f"/fileLoggerParameters:LogFile={ROOT / 'build' / f'build-{args.year}.log'};Verbosity=normal",
    ]
    if toolset:
        command.insert(4, f"/p:PlatformToolset={toolset}")
    log = ROOT / "build" / f"console-{args.year}.log"
    log.parent.mkdir(parents=True, exist_ok=True)
    with log.open("w", encoding="utf-8") as output:
        result = subprocess.run(command, cwd=ROOT, env=environment(), stdout=output, stderr=subprocess.STDOUT)
    if result.returncode:
        print(log.read_text(encoding="utf-8", errors="replace")[-8000:])
        raise SystemExit(result.returncode)
    print(f"Cinema 4D {args.year} Release build passed (toolset={toolset or 'default'}). Log: {log}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--year", type=int, choices=[2023, 2024, 2025, 2026], default=2026)
    parser.add_argument("--generator", default="")
    parser.add_argument("--toolset", default="")
    parser.add_argument("--configure-only", action="store_true")
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--jobs", type=int, default=1)
    args = parser.parse_args()
    if args.year < 2026:
        legacy_build(args)
        return
    cmake = locate_cmake()
    generator = args.generator or detect_vs_generator()
    sdk = ROOT / ".sdk" / "2026"
    build = ROOT / "build" / "windows2026"
    build.mkdir(parents=True, exist_ok=True)
    if not (sdk / "CMakeLists.txt").is_file():
        raise SystemExit("Extract Cinema 4D 2026 sdk.zip into .sdk/2026 first.")
    if not args.build_only:
        command = [
            cmake,
            "-S", str(sdk),
            "-B", str(build),
            "-G", generator,
            "-A", "x64",
            "-D", f"MAXON_SDK_MODULES_DIR={ROOT / 'plugins'}",
            "-D", f"MAXON_SDK_CUSTOM_PATHS_FILE={ROOT / 'build' / 'unused_paths.txt'}",
            "-D", f"Python3_EXECUTABLE={sys.executable}",
        ]
        if args.toolset:
            command += ["-T", args.toolset]
        run(command)
    if not args.configure_only:
        build_cmd = [
            cmake,
            "--build", str(build),
            "--config", "Release",
            "--target", "c4d_marking_menu",
        ]
        if args.jobs > 1:
            build_cmd += ["--parallel", str(args.jobs)]
        build_cmd += [
            "--",
            "/nodeReuse:false",
            "/verbosity:minimal",
            "/nologo",
            "/fileLogger",
            f"/fileLoggerParameters:LogFile={ROOT / 'build' / 'build-2026.log'};Verbosity=normal",
        ]
        run(build_cmd)
        print("Cinema 4D 2026 Release build passed.")


if __name__ == "__main__":
    main()
