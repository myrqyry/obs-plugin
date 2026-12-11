"""Exercise the real CLI with independent disposable Git repositories."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).with_name("runtime-pins.py")
HEADER = "asset-worker.hpp"
REL = Path("src/runtime") / HEADER
MANIFEST = Path("src/runtime/origin.json")
OLD = b"// SPDX-License-Identifier: GPL-2.0-or-later\n#pragma once\n"
NEW = OLD + b"// updated\n"


class RuntimePinsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.source = Path(self.tmp.name) / "starter"
        self.consumer = Path(self.tmp.name) / "consumer"
        for root in (self.source, self.consumer):
            (root / REL.parent).mkdir(parents=True)
            self.git(root, "init", "-q")
            self.git(root, "config", "user.name", "Test")
            self.git(root, "config", "user.email", "test@example.invalid")
            (root / REL).write_bytes(OLD)
            self.commit(root)
        self.git(self.source, "remote", "add", "origin", "https://github.com/myrqyry/obs-plugin.git")
        self.old = self.git(self.source, "rev-parse", "HEAD").strip()
        (self.source / REL).write_bytes(NEW)
        self.commit(self.source)
        self.new = self.git(self.source, "rev-parse", "HEAD").strip()

    def git(self, root, *args):
        return subprocess.check_output(["git", "-C", str(root), *args], text=True)

    def commit(self, root):
        self.git(root, "add", ".")
        self.git(root, "commit", "-qm", "fixture")

    def invoke(self, action, *args):
        return subprocess.run([sys.executable, str(SCRIPT), action,
                               "--consumer", str(self.consumer),
                               "--source", str(self.source), *args],
                              capture_output=True, text=True)

    def pin(self, revision, *extra):
        return self.invoke("pin", "--revision", revision, "--header", HEADER, *extra)

    def ok(self, result):
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_enroll_old_revision_not_source_worktree(self):
        (self.source / REL).write_bytes(b"uncommitted source")
        self.ok(self.pin(self.old))
        self.assertEqual((self.consumer / REL).read_bytes(), OLD)
        self.ok(self.invoke("check"))
        pin = json.loads((self.consumer / MANIFEST).read_text())["headers"][HEADER]
        self.assertEqual(pin["commit"], self.old)
        self.assertEqual(pin["sha256"], hashlib.sha256(OLD).hexdigest())

    def test_update_verified_pin_and_detect_drift(self):
        self.ok(self.pin(self.old))
        self.commit(self.consumer)
        self.ok(self.pin(self.new))
        self.assertEqual((self.consumer / REL).read_bytes(), NEW)
        self.ok(self.invoke("check"))
        (self.consumer / REL).write_bytes(b"local drift")
        self.assertNotEqual(self.invoke("check").returncode, 0)

    def test_unpinned_mismatch_refuses_without_exact_reviewed_baseline(self):
        self.assertNotEqual(self.pin(self.new).returncode, 0)
        self.assertFalse((self.consumer / MANIFEST).exists())
        self.assertEqual((self.consumer / REL).read_bytes(), OLD)
        self.assertNotEqual(self.pin(self.new, "--baseline", HEADER + "=" + "0"*64).returncode, 0)
        self.ok(self.pin(self.new, "--baseline", HEADER + "=" + hashlib.sha256(OLD).hexdigest()))
        self.ok(self.invoke("check"))

    def test_dirty_consumer_refused_even_with_baseline(self):
        (self.consumer / REL).write_bytes(b"work in progress")
        self.assertNotEqual(self.pin(self.new, "--baseline", HEADER + "=" +
                           hashlib.sha256(b"work in progress").hexdigest()).returncode, 0)
        self.assertEqual((self.consumer / REL).read_bytes(), b"work in progress")

    def test_invalid_revision_and_header_refused(self):
        self.assertNotEqual(self.pin("HEAD").returncode, 0)
        self.assertNotEqual(self.invoke("pin", "--revision", self.old,
                                       "--header", "../outside.hpp").returncode, 0)
        self.assertFalse((self.consumer / MANIFEST).exists())

    def test_explicit_add_can_enroll_missing_header_without_overwriting(self):
        other = "realtime-handoff.hpp"
        (self.source / REL.parent / other).write_bytes(NEW)
        self.commit(self.source)
        revision = self.git(self.source, "rev-parse", "HEAD").strip()
        path = self.consumer / REL.parent / other
        args = ("--revision", revision, "--header", other)
        self.assertNotEqual(self.invoke("pin", *args).returncode, 0)
        self.assertFalse(path.exists())
        path.write_bytes(b"untracked work")
        self.assertNotEqual(self.invoke("pin", *args, "--add").returncode, 0)
        self.assertEqual(path.read_bytes(), b"untracked work")
        path.unlink()
        self.ok(self.invoke("pin", *args, "--add"))
        self.assertEqual(path.read_bytes(), NEW)
        self.ok(self.invoke("check"))

    def test_add_creates_runtime_directory_only_under_existing_src(self):
        self.git(self.consumer, "rm", str(REL))
        self.commit(self.consumer)
        (self.consumer / REL.parent.parent).mkdir(exist_ok=True)
        self.ok(self.pin(self.old, "--add"))
        self.assertEqual((self.consumer / REL).read_bytes(), OLD)
        self.ok(self.invoke("check"))

    def test_refuses_unrelated_source_origin(self):
        self.git(self.source, "remote", "set-url", "origin", "https://example.invalid/other.git")
        self.assertNotEqual(self.pin(self.old).returncode, 0)
        self.assertFalse((self.consumer / MANIFEST).exists())

    def test_preflights_every_selected_header_before_any_write(self):
        other = "worker-state.hpp"
        (self.source / REL.parent / other).write_bytes(NEW)
        self.commit(self.source)
        latest = self.git(self.source, "rev-parse", "HEAD").strip()
        (self.consumer / REL.parent / other).write_bytes(OLD)
        self.commit(self.consumer)
        result = self.pin(latest, "--baseline", HEADER + "=" + hashlib.sha256(OLD).hexdigest(),
                          "--header", other)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual((self.consumer / REL).read_bytes(), OLD)
        self.assertFalse((self.consumer / MANIFEST).exists())

    def test_manifest_digest_cannot_claim_different_source(self):
        self.ok(self.pin(self.old))
        manifest = self.consumer / MANIFEST
        data = json.loads(manifest.read_text())
        data["headers"][HEADER]["commit"] = self.new
        manifest.write_text(json.dumps(data))
        self.assertNotEqual(self.invoke("check").returncode, 0)


if __name__ == "__main__":
    unittest.main()
