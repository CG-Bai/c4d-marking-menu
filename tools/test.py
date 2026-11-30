from pathlib import Path
import subprocess
from build import ROOT, locate_cmake, environment

cmake = locate_cmake()
directory = ROOT / "build" / "tests"
for command in [
    [cmake, "-S", str(ROOT / "tests"), "-B", str(directory), "-G", "Visual Studio 18 2026", "-A", "x64"],
    [cmake, "--build", str(directory), "--config", "Release", "--", "/verbosity:minimal", "/nologo"],
    [str(directory / "Release" / "gesture_math_test.exe")],
    [str(directory / "Release" / "mode_edit_test.exe")],
    [str(directory / "Release" / "async_dialog_test.exe")],
    [str(directory / "Release" / "button_function_clipboard_test.exe")],
]:
    subprocess.run(command, cwd=ROOT, env=environment(), check=True)
