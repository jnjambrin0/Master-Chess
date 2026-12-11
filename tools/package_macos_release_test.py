#!/usr/bin/env python3
"""No-ship regression tests for the local unsigned packaging policy."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import plistlib
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


spec = importlib.util.spec_from_file_location(
    "package_macos_release", Path(__file__).with_name("package_macos_release.py")
)
assert spec is not None and spec.loader is not None
PACKAGE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(PACKAGE)


class UnsignedPackageTest(unittest.TestCase):
    def test_unsigned_never_discovers_signs_or_notarizes(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary).resolve()
            app = root / "Custom.app"
            app.mkdir()
            engine = root / "custom-engine"
            engine.touch()
            compliance = root / "compliance"
            staging = root / "staging"
            staging.mkdir()
            dmg = root / "test.dmg"
            dmg.touch()
            arguments = [
                "package_macos_release.py", "--unsigned", "--skip-build",
                "--app", str(app), "--engine", str(engine),
                "--compliance-dir", str(compliance), "--out-dir", str(root),
            ]
            with (
                patch.object(sys, "argv", arguments),
                patch.object(PACKAGE, "discover_developer_id", side_effect=AssertionError("identity discovery")),
                patch.object(PACKAGE, "sign_release", side_effect=AssertionError("sign release")),
                patch.object(PACKAGE, "sign_path", side_effect=AssertionError("sign path")),
                patch.object(PACKAGE, "notarize", side_effect=AssertionError("notarize")),
                patch.object(PACKAGE, "run_command", return_value={"pass": True}) as command,
                patch.object(PACKAGE, "copy_release_inputs", return_value={
                    "pass": True, "staging": str(staging), "app": str(app),
                }) as copy,
                patch.object(PACKAGE, "create_dmg", return_value=(dmg, {"pass": True})),
                patch.object(PACKAGE, "verify_release", return_value=[{"pass": True}]) as verify,
                contextlib.redirect_stdout(io.StringIO()),
            ):
                self.assertEqual(PACKAGE.main(), 0)
            copy.assert_called_once_with(app, engine, compliance, root)
            verify.assert_called_once_with(app, dmg, run_gui_smoke=True, unsigned=True)
            invoked = command.call_args.args[1]
            self.assertEqual(invoked[0], sys.executable)
            self.assertIn(str(compliance), invoked)
            self.assertIn(str(app), invoked)
            self.assertIn(str(engine), invoked)
            report = json.loads((root / "task-047-package-report.json").read_text())
            self.assertTrue(report["pass"])
            self.assertTrue(report["unsigned"])
            self.assertTrue(next(record for record in report["records"] if record.get("event") == "release.identity")["skipped"])
            self.assertTrue(next(record for record in report["records"] if record.get("event") == "release.notarization")["skipped"])

    def test_unsigned_rejects_explicit_signing_identity_before_any_work(self) -> None:
        with (
            patch.object(sys, "argv", ["package", "--unsigned", "--identity", "test"]),
            patch.object(PACKAGE, "run_command", side_effect=AssertionError("external command")),
            contextlib.redirect_stderr(io.StringIO()),
        ):
            with self.assertRaises(SystemExit) as error:
                PACKAGE.main()
            self.assertEqual(error.exception.code, 2)

    def test_gui_smoke_uses_temporary_isolated_settings(self) -> None:
        def observe_settings(label: str, command: list[str]) -> dict[str, bool]:
            self.assertEqual(label, "gui smoke")
            self.assertEqual(command[1:3], ["--smoke-exit", "--smoke-settings-dir"])
            self.assertTrue(Path(command[3]).is_dir())
            return {"pass": True}

        with patch.object(PACKAGE, "run_command", side_effect=observe_settings) as command:
            self.assertTrue(PACKAGE.run_gui_smoke_check("gui smoke", Path("Review.app"))["pass"])
        settings_dir = command.call_args.args[1][3]
        self.assertFalse(Path(settings_dir).exists())

    def test_mount_parses_stdout_without_deprecation_warning(self) -> None:
        mount = "/Volumes/Review"
        stdout = plistlib.dumps({"system-entities": [{"mount-point": mount}]}).decode()
        completed = subprocess.CompletedProcess([], 0, stdout, "hdiutil: WARNING: deprecated\n")
        with patch.object(PACKAGE.subprocess, "run", return_value=completed) as command:
            path, record = PACKAGE.mount_dmg(Path("review.dmg"))
        self.assertEqual(path, Path(mount))
        self.assertTrue(record["pass"])
        self.assertIn("WARNING", record["output_tail"])
        self.assertEqual(command.call_args.kwargs["stderr"], subprocess.PIPE)

    def test_mount_metadata_failure_is_a_required_failure(self) -> None:
        for stdout in ("invalid", plistlib.dumps({"system-entities": []}).decode()):
            with self.subTest(stdout=stdout):
                completed = subprocess.CompletedProcess([], 0, stdout, "")
                with patch.object(PACKAGE.subprocess, "run", return_value=completed):
                    path, record = PACKAGE.mount_dmg(Path("review.dmg"))
                self.assertIsNone(path)
                self.assertFalse(record["pass"])
                self.assertTrue(record["required"])

    def test_mounted_smoke_exception_still_detaches_volume(self) -> None:
        with (
            patch.object(PACKAGE, "mount_dmg", return_value=(Path("/Volumes/Review"), {"pass": True})),
            patch.object(PACKAGE, "run_command", return_value={"pass": True}) as command,
            patch.object(PACKAGE, "run_gui_smoke_check", side_effect=[{"pass": True}, OSError("synthetic smoke failure")]),
        ):
            with self.assertRaises(OSError):
                PACKAGE.verify_release(Path("Review.app"), Path("review.dmg"), run_gui_smoke=True, unsigned=True)
        self.assertEqual(command.call_args.args, ("detach dmg", ["hdiutil", "detach", "/Volumes/Review"]))


if __name__ == "__main__":
    unittest.main()
