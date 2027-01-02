#!/usr/bin/env python3
"""Build the vendored CPU-only core, without fetching dependencies or models."""
import pathlib, os, shutil, subprocess, sys
root = pathlib.Path(__file__).resolve().parents[1]
os.chdir(root)
win = "--windows" in sys.argv
folder = root / "build" / ("brain-win" if win else "brain-native")
folder.mkdir(parents=True, exist_ok=True)
args = ["cmake", "-S", "tools/brain-build", "-B", str(folder), "-DCMAKE_BUILD_TYPE=Release",
        "-DFETCHCONTENT_FULLY_DISCONNECTED=ON"]
if win:
    # CI already uses the mingw POSIX toolchain for the Go DLL.
    args += ["-DCMAKE_SYSTEM_NAME=Windows", "-DCMAKE_SYSTEM_PROCESSOR=x86_64",
             "-DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix",
             "-DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix"]
subprocess.run(args, check=True)
subprocess.run(["cmake", "--build", str(folder), "--target", "MANTRA-Brain", "--parallel", str(min(4, os.cpu_count() or 1))], check=True)
name = "MANTRA-Brain.exe" if win else "MANTRA-Brain"
shutil.copyfile(folder / name, root / "build" / name)
