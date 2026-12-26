"""Run show firmware tests and browser audio tests without a device or network."""
from argparse import ArgumentParser
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
EXT = ROOT / "firmware-extension"


def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("--compiler", default="c++")
    args = cli.parse_args()
    source = (EXT / "BenchFeatures.cpp").read_text(encoding="utf-8")
    first = source.index("bool readInteger(")
    with tempfile.TemporaryDirectory(prefix="cc-show-") as tmp:
        stage = Path(tmp)
        (stage / "ShowInteger.inc").write_text(
            source[first:source.index("\n}", first) + 2] + "\n" +
            source[source.index("bool liveInput("):source.index("\n}", source.index("bool canPerform(")) + 2],
            encoding="utf-8")
        exe = stage / "show_tests.exe"
        subprocess.run([
            *shlex.split(args.compiler), "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-I", str(EXT), "-I", str(stage), str(ROOT / "tools/show_tests.cpp"),
            "-o", str(exe)
        ], check=True)
        subprocess.run([str(exe)], check=True)
    subprocess.run(["node", str(ROOT / "tools/show_audio_tests.js")], check=True)


if __name__ == "__main__":
    main()
