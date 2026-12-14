#!/usr/bin/env python3
"""Builds and runs tests/dsp_test.cpp with the SDK's zig (native), from any folder. Exit code = the test's.
Where the SDK has no zig yet, a system g++ or clang++ is used instead (same flags).

On Linux / WSL, tools/check_linux.sh also runs it under AddressSanitizer / UBSan with g++.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
TESTS = ["dsp_test"]   # tests/<name>.cpp, each built against src/ and run with no arguments


def compiler():
    for py in (os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts", "python.exe"),
               os.path.join(SDK, ".sdk-tools", "zigenv", "bin", "python")):
        if os.path.isfile(py):
            return [py, "-m", "ziglang", "c++"]
    import shutil
    for cc in ("g++", "clang++"):
        if shutil.which(cc):
            return [cc]
    sys.exit("No zig in %s/.sdk-tools: run `python tools/build.py examples/SimpleSynth` in the SDK once to install it."
             % SDK)


def demo(cxx):
    """tests/render_demo.cpp -> build/strumz-demo.wav, and docs/demo/strumz-demo.mp3 when ffmpeg is on the PATH."""
    import shutil
    exe = os.path.join(PROJ, "build", "render_demo" + (".exe" if os.name == "nt" else ""))
    subprocess.check_call(cxx + ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-I" + os.path.join(PROJ, "src"),
                                 os.path.join(PROJ, "tests", "render_demo.cpp"), "-o", exe])
    wav = os.path.join(PROJ, "build", "strumz-demo.wav")
    subprocess.check_call([exe, wav])
    if shutil.which("ffmpeg"):
        os.makedirs(os.path.join(PROJ, "docs", "demo"), exist_ok=True)
        subprocess.check_call(["ffmpeg", "-loglevel", "error", "-y", "-i", wav, "-codec:a", "libmp3lame", "-b:a", "192k",
                               "-metadata", "title=Strumz demo", "-metadata", "artist=GreasyCratez",
                               os.path.join(PROJ, "docs", "demo", "strumz-demo.mp3")])
    else:
        print("demo: no ffmpeg on the PATH, so no mp3 (the wav is in build/)")


def main():
    cxx = compiler()
    os.makedirs(os.path.join(PROJ, "build"), exist_ok=True)
    if "--demo" in sys.argv:
        demo(cxx)
        return
    for name in TESTS:
        exe = os.path.join(PROJ, "build", name + (".exe" if os.name == "nt" else ""))
        subprocess.check_call(cxx + ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Wshadow", "-Werror",
                                     "-I" + os.path.join(PROJ, "src"), os.path.join(PROJ, "tests", name + ".cpp"),
                                     "-o", exe])
        r = subprocess.call([exe])
        if r:
            sys.exit(r)


if __name__ == "__main__":
    main()
