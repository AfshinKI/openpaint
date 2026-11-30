#!/usr/bin/env python3
"""Compare formatter output without editing source; tool failures fail the check."""

import argparse
import subprocess
import tempfile
from pathlib import Path


def formatted_bytes(path, root, clang_format, qmlformat):
    if path.suffix != ".qml":
        return subprocess.run([clang_format, str(path)], capture_output=True,
                              check=True).stdout
    # qmlformat writes stdout through the Windows CRT's text-mode FILE*, which
    # can translate LF even with --newline unix. Read a temporary file instead.
    # Select the nearest repository settings explicitly so moving the copy does
    # not change settings discovery or consult unrelated temporary-directory INIs.
    settings = None
    for directory in path.parents:
        candidate = directory / ".qmlformat.ini"
        if candidate.is_file():
            settings = candidate
            break
        if directory == root:
            break
    with tempfile.TemporaryDirectory(prefix="openpaint-format-") as temporary:
        copy = Path(temporary) / path.name
        copy.write_bytes(path.read_bytes())
        options = ["--settings", str(settings)] if settings else ["--ignore-settings"]
        subprocess.run([qmlformat, "--newline", "unix", "--inplace", *options, str(copy)],
                       capture_output=True, check=True)
        return copy.read_bytes()


def check_paths(root, clang_format, qmlformat):
    paths = sorted(path for directory in ("src", "tests", "qml")
                   for path in (root / directory).rglob("*")
                   if path.suffix in {".cpp", ".mm", ".h", ".hpp", ".qml"})
    failed = False
    for path in paths:
        if formatted_bytes(path, root, clang_format, qmlformat) != path.read_bytes():
            print(f"Formatting required: {path.relative_to(root)}")
            failed = True
    if not failed:
        print(f"Formatting passed ({len(paths)} C++/QML files).")
    return int(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--clang-format", required=True)
    parser.add_argument("--qmlformat", required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    return check_paths(root, args.clang_format, args.qmlformat)


if __name__ == "__main__":
    raise SystemExit(main())
