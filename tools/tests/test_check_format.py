"""Formatting remains byte-exact across stdout newline conventions."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location(
    "check_format", Path(__file__).resolve().parents[1] / "check_format.py")
CHECKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CHECKER)


class FormatTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.path = self.root / "qml" / "Fixture.qml"
        self.path.parent.mkdir()
        self.canonical = b"import QtQuick\n\nItem {\n}\n"
        self.path.write_bytes(self.canonical)

    def format_copy(self, command, **kwargs):
        self.assertTrue(kwargs["check"])
        self.assertEqual(command[:4], ["qmlformat", "--newline", "unix", "--inplace"])
        copy = Path(command[-1])
        self.assertNotEqual(copy, self.path)
        copy.write_bytes(self.canonical)
        # Text-mode stdout has no effect on the byte comparison.
        return subprocess.CompletedProcess(command, 0, stdout=b"diagnostic\r\n")

    def test_lf_source_ignores_stdout_translation_and_is_preserved(self):
        with patch.object(CHECKER.subprocess, "run", side_effect=self.format_copy) as run:
            self.assertEqual(CHECKER.check_paths(self.root, "clang-format", "qmlformat"), 0)
        self.assertIn("--ignore-settings", run.call_args.args[0])
        self.assertEqual(self.path.read_bytes(), self.canonical)
        self.assertFalse(Path(run.call_args.args[0][-1]).exists())

    def test_crlf_source_and_indentation_still_fail_without_mutation(self):
        for source in (self.canonical.replace(b"\n", b"\r\n"),
                       self.canonical.replace(b"Item", b"  Item")):
            with self.subTest(source=source):
                self.path.write_bytes(source)
                with patch.object(CHECKER.subprocess, "run", side_effect=self.format_copy):
                    self.assertEqual(CHECKER.check_paths(self.root, "clang-format", "qmlformat"), 1)
                self.assertEqual(self.path.read_bytes(), source)

    def test_nearest_repository_settings_are_explicit(self):
        (self.root / ".qmlformat.ini").write_bytes(b"[General]\nIndentWidth=4\n")
        nearest = self.path.parent / ".qmlformat.ini"
        nearest.write_bytes(b"[General]\nIndentWidth=2\n")
        with patch.object(CHECKER.subprocess, "run", side_effect=self.format_copy) as run:
            CHECKER.formatted_bytes(self.path, self.root, "clang-format", "qmlformat")
        self.assertEqual(run.call_args.args[0][4:6], ["--settings", str(nearest)])

    def test_formatter_failure_is_not_accepted(self):
        with patch.object(CHECKER.subprocess, "run",
                          side_effect=subprocess.CalledProcessError(1, "qmlformat")):
            with self.assertRaises(subprocess.CalledProcessError):
                CHECKER.check_paths(self.root, "clang-format", "qmlformat")
        self.assertEqual(self.path.read_bytes(), self.canonical)

    def test_cpp_output_remains_byte_exact(self):
        source = self.root / "src" / "fixture.cpp"
        source.parent.mkdir()
        source.write_bytes(b"int value;\n")
        with patch.object(CHECKER.subprocess, "run", return_value=
                          subprocess.CompletedProcess([], 0, stdout=b"int value;\r\n")) as run:
            result = CHECKER.formatted_bytes(source, self.root, "clang-format", "qmlformat")
        self.assertEqual(run.call_args.args[0], ["clang-format", str(source)])
        self.assertNotEqual(result, source.read_bytes())


if __name__ == "__main__":
    unittest.main()
