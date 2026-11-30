import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
GENERATOR = ROOT / "scripts/init-plugin.py"


class InitPluginTests(unittest.TestCase):
    def invoke(self, dest, name="test-starter", *extra):
        return subprocess.run(
            [sys.executable, str(GENERATOR), str(dest), "--name", name,
             "--display-name", "Test Starter", "--author", "Developer",
             "--email", "dev@example.com", "--website", "https://example.com",
             "--bundle-id", "org.example.teststarter", *extra],
            capture_output=True, text=True,
        )

    def test_creates_consistent_project_and_excludes_build_outputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest)
            self.assertEqual(result.returncode, 0, result.stderr)
            spec = json.loads((dest / "buildspec.json").read_text())
            self.assertEqual(spec["name"], "test-starter")
            self.assertEqual(spec["displayName"], "Test Starter")
            self.assertEqual(spec["platformConfig"]["macos"]["bundleId"], "org.example.teststarter")
            self.assertIn('Plugin.Name="Test Starter"', (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("module: test-starter", (dest / ".github/workflows/shared-ci.yml").read_text())
            self.assertEqual((dest / "LICENSE").read_bytes(), (ROOT / "LICENSE").read_bytes())
            self.assertFalse((dest / ".git").exists())
            self.assertFalse((dest / "build_local").exists())
            self.assertEqual((dest / "docs/ENGINEERING_GUIDE.md").read_bytes(),
                             (ROOT / "docs/ENGINEERING_GUIDE.md").read_bytes())
            self.assertFalse((dest / "docs/PATTERN_SOURCES.md").exists())
            portable = {"obs-module-lifecycle", "obs-gpu-filter", "obs-realtime-worker",
                        "obs-native-dock", "obs-optional-interop", "obs-plugin-qualification"}
            actual = {p.parent.name for p in (dest / "skills").glob("*/SKILL.md")}
            self.assertEqual(actual, portable)
            for name in portable:
                path = Path("skills") / name / "SKILL.md"
                self.assertEqual((dest / path).read_bytes(), (ROOT / path).read_bytes())
            self.assertTrue((dest / "skills/README.md").is_file())
            self.assertNotIn("obs-starter-maintenance", (dest / "skills/README.md").read_text())
            self.assertIn("skills/README.md", (dest / "AGENTS.md").read_text())
            self.assertIn("docs/ENGINEERING_GUIDE.md", (dest / "AGENTS.md").read_text())
            self.assertNotIn("original OBS 31.1.1", (dest / "AGENTS.md").read_text())
            self.assertEqual((dest / "build-aux/run-clang-format").read_bytes(),
                             (ROOT / "build-aux/.run-format.zsh").read_bytes())

    def test_features_compose_with_canonical_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest, "test-starter", "--feature", "solid-source",
                                 "--feature", "audio-gain", "--feature", "video-dim", "--feature", "native-dock")
            self.assertEqual(result.returncode, 0, result.stderr)
            spec = json.loads((dest / "buildspec.json").read_text())
            self.assertEqual(spec["starter"], {"schemaVersion": 1,
                             "features": ["audio-gain", "native-dock", "solid-source", "video-dim"]})
            self.assertIn("AudioGain.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("SolidSource.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("VideoDim.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("NativeDock.Name", (dest / "data/locale/en-US.ini").read_text())

    def test_rejects_unknown_and_duplicate_features(self):
        with tempfile.TemporaryDirectory() as tmp:
            for features in (("nonexistent",), ("audio-gain", "audio-gain")):
                dest = Path(tmp) / "created"
                args = [arg for feature in features for arg in ("--feature", feature)]
                self.assertNotEqual(self.invoke(dest, "safe", *args).returncode, 0)
                self.assertFalse(dest.exists())

    def test_rejects_unsafe_name_and_preserves_existing_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest, "../bad")
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(dest.exists())
            dest.mkdir()
            sentinel = dest / "owned"
            sentinel.write_text("keep")
            result = self.invoke(dest)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(sentinel.read_text(), "keep")

    def test_rejects_metadata_injection(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest, "safe", "--display-name", "Name\nPlugin.Description=bad")
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(dest.exists())


if __name__ == "__main__":
    unittest.main()
