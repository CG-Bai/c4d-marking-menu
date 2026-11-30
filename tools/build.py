"""Build through Maxon's unmodified SDK CMake scripts using local MSVC tools."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def locate_cmake():
    found = shutil.which("cmake")
    if found:
        return found
    vs = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio"
    choices = list(vs.glob("**/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"))
    if not choices:
        raise SystemExit("CMake 3.30+ is required; no installed CMake was found.")
    return str(choices[-1])


def environment():
    # MSBuild/.NET rejects environments containing both PATH and Path.
    env = {k: v for k, v in os.environ.items() if k.upper() != "PATH"}
    env["Path"] = os.environ.get("PATH", "")
    env["VSLANG"] = "1033"
    return env


def run(args):
    subprocess.run(args, cwd=ROOT, env=environment(), check=True)


LEGACY_SDKS = {2023: "2023_0_1", 2024: "2024_0_2", 2025: "2025_0_1"}


def locate_msbuild():
    vs = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio"
    choices = list(vs.glob("**/MSBuild/Current/Bin/MSBuild.exe"))
    if not choices:
        raise SystemExit("Install MSVC Build Tools first.")
    return str(choices[-1])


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
    shutil.copytree(ROOT / "plugins/c4d_marking_menu/source", stage / "plugins/c4d_marking_menu/source", dirs_exist_ok=True)
    shutil.copytree(ROOT / "plugins/c4d_marking_menu/res", stage / "plugins/c4d_marking_menu/res", dirs_exist_ok=True)
    project = stage / "plugins/c4d_marking_menu/project"
    project.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "plugins/c4d_marking_menu/project/projectdefinition.txt", project / "projectdefinition.txt")
    solution = stage / "plugins/project"
    solution.mkdir(parents=True, exist_ok=True)
    (solution / "projectdefinition.txt").write_text("Platform=Win64\nType=Solution\nSolution=plugins/c4d_marking_menu\n")
    if not args.build_only:
        subprocess.run([str(tool), f"g_updateproject={stage}", "g_disableConsoleOutput=true"],
                       cwd=tool.parent, env=environment(), check=True)
    if args.configure_only:
        return
    command = [locate_msbuild(), str(solution / "plugins.sln"), "/p:Configuration=Release", "/p:Platform=x64",
               f"/p:PlatformToolset={args.toolset or 'v145'}", f"/m:{args.jobs}", "/verbosity:quiet", "/nologo",
               "/fileLogger", f"/fileLoggerParameters:LogFile={ROOT / 'build' / f'build-{args.year}.log'};Verbosity=normal"]
    log = ROOT / "build" / f"console-{args.year}.log"
    with log.open("w", encoding="utf-8") as output:
        result = subprocess.run(command, cwd=ROOT, env=environment(), stdout=output, stderr=subprocess.STDOUT)
    if result.returncode:
        print(log.read_text(encoding="utf-8", errors="replace")[-8000:])
        raise SystemExit(result.returncode)
    print(f"Cinema 4D {args.year} Release build passed. Log: {log}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--year", type=int, choices=[2023, 2024, 2025, 2026], default=2026)
    parser.add_argument("--generator", default="Visual Studio 18 2026")
    parser.add_argument("--toolset", default="")
    parser.add_argument("--configure-only", action="store_true")
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--jobs", type=int, default=6)
    args = parser.parse_args()
    if args.year < 2026:
        legacy_build(args)
        return
    cmake = locate_cmake()
    sdk = ROOT / ".sdk" / "2026"
    build = ROOT / "build" / "windows2026"
    if not (sdk / "CMakeLists.txt").is_file():
        raise SystemExit("Extract Cinema 4D 2026 sdk.zip into .sdk/2026 first.")
    if not args.build_only:
        command = [cmake, "-S", str(sdk), "-B", str(build), "-G", args.generator, "-A", "x64",
                   "-D", f"MAXON_SDK_MODULES_DIR={ROOT / 'plugins'}",
                   "-D", f"MAXON_SDK_CUSTOM_PATHS_FILE={ROOT / 'build' / 'unused_paths.txt'}",
                   "-D", f"Python3_EXECUTABLE={sys.executable}"]
        if args.toolset:
            command += ["-T", args.toolset]
        run(command)
    if not args.configure_only:
        run([cmake, "--build", str(build), "--config", "Release", "--target", "c4d_marking_menu",
             "--parallel", str(args.jobs), "--", "/verbosity:minimal", "/nologo",
             "/fileLogger", f"/fileLoggerParameters:LogFile={ROOT / 'build' / 'build.log'};Verbosity=normal"])


if __name__ == "__main__":
    main()
