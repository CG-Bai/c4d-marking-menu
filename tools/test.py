"""Configure, compile, and run standalone C++ unit tests without requiring Cinema 4D."""
import argparse
import subprocess
from build import ROOT, detect_vs_generator, environment, locate_cmake

parser = argparse.ArgumentParser()
parser.add_argument("--generator", default="")
args = parser.parse_args()

cmake = locate_cmake()
generator = args.generator or detect_vs_generator()
directory = ROOT / "build" / "tests"
test_binaries = [
    "gesture_math_test.exe",
    "mode_edit_test.exe",
    "async_dialog_test.exe",
    "button_function_clipboard_test.exe",
    "search_and_library_test.exe",
    "command_drag_and_preview_test.exe",
    "installer_core_test.exe",
]

for command in [
    [cmake, "-S", str(ROOT / "tests"), "-B", str(directory), "-G", generator, "-A", "x64"],
    [cmake, "--build", str(directory), "--config", "Release", "--", "/verbosity:minimal", "/nologo"],
    *[[str(directory / "Release" / exe)] for exe in test_binaries],
]:
    subprocess.run(command, cwd=ROOT, env=environment(), check=True)
