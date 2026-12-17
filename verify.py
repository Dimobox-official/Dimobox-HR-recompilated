"""Compile and run the standalone checks. No game files or Android SDK required."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default=os.environ.get("CC", "clang"))
    parser.add_argument("--jdk", type=Path, help="JDK home for optional Java tests")
    args = parser.parse_args()
    tests = Path(__file__).resolve().parent / "arm64" / "tests"
    with tempfile.TemporaryDirectory() as work:
        if args.jdk:
            app = tests.parent / "app"
            src = app / "src/main/java/com/dimobox/hrrecomp"
            cases = ["GamepadTest", "LaunchTest", "FrameReportTest"]
            subprocess.run([args.jdk / "bin/javac", "-encoding", "UTF-8", "--release", "8",
                            "-d", work, src / "MenuInput.java", src / "LevelSkip.java",
                            src / "Gamepad.java", src / "FrameReport.java",
                            src / "EngineLaunch.java", *(app / "tests" / (f+".java") for f in cases)],
                           check=True)
            for test in cases:
                subprocess.run([args.jdk / "bin/java", "-cp", work,
                                "com.dimobox.hrrecomp." + test], check=True, timeout=30)
        for name in ("controller.c", "render/test_lighting.c", "frame_clock.cpp"):
            src = tests / name
            binary = Path(work) / (src.stem + (".exe" if os.name == "nt" else ""))
            flags = ["--driver-mode=g++", "-std=c++17"] if src.suffix == ".cpp" else ["-std=gnu11"]
            if os.name == "nt":
                flags.append("-static")
            subprocess.run([args.cc, *flags, "-O2", "-fno-strict-aliasing", src, "-o", binary],
                           check=True)
            subprocess.run([binary], check=True, timeout=30)


if __name__ == "__main__":
    main()
