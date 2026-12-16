import importlib.util
import json
from unittest import mock
import argparse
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
            self.assertEqual(spec["description"], "Native OBS plugin")
            self.assertEqual((dest / "buildspec.schema.json").read_bytes(),
                             (ROOT / "buildspec.schema.json").read_bytes())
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
            self.assertTrue((dest / "src/features/cuda-gl-edge.cu").is_file())
            # Every tracked runtime helper is inherited byte-for-byte,
            # including new helpers without a second manual inventory.
            runtime = subprocess.check_output(
                ["git", "ls-files", "-z", "--", "src/runtime/"], cwd=ROOT
            ).split(b"\0")
            expected_runtime = {Path(name.decode("utf-8")) for name in runtime if name}
            self.assertTrue(expected_runtime)
            actual_runtime = {p.relative_to(dest) for p in (dest / "src/runtime").rglob("*") if p.is_file()}
            self.assertEqual(actual_runtime, expected_runtime)
            for header in expected_runtime:
                self.assertEqual((dest / header).read_bytes(), (ROOT / header).read_bytes())
            for name in ("Cargo.toml", "Cargo.lock", "src/lib.rs", "src/preprocess.rs"):
                rust = Path("src/rust/pixels") / name
                self.assertEqual((dest / rust).read_bytes(), (ROOT / rust).read_bytes())
            for name in ("runtime.cpp", "runtime-obs.cpp", "onnx-model.cpp", "onnx-readback.cpp", "cuda-gl-probe.cu", "verify-cuda-gl.sh", "benchmark-reduced-staging.cpp", "benchmark-reduced-staging.sh", "modnet-reference.py", "animegan-reference.py", "iat-reference.py", "verify-iat-output-order.py"):
                test = Path("tests") / name
                self.assertEqual((dest / test).read_bytes(), (ROOT / test).read_bytes())
            self.assertTrue((dest / "tests/test_libobs_version_gate.py").is_file())
            self.assertFalse((dest / "tests/test_evals_consistency.py").exists())
            portable = {"obs-module-lifecycle", "obs-gpu-filter", "obs-realtime-worker",
                        "obs-native-dock", "obs-optional-interop", "obs-plugin-qualification", "obs-visual-showcase"}
            actual = {p.parent.name for p in (dest / "skills").glob("*/SKILL.md")}
            self.assertEqual(actual, portable)
            for name in portable:
                path = Path("skills") / name / "SKILL.md"
                self.assertEqual((dest / path).read_bytes(), (ROOT / path).read_bytes())
            for name in ("CMakeLists.txt", "capture.cpp", "capture.py"):
                path = Path("scripts/visual-showcase") / name
                self.assertEqual((dest / path).read_bytes(), (ROOT / path).read_bytes())
            self.assertTrue((dest / "skills/README.md").is_file())
            self.assertNotIn("obs-starter-maintenance", (dest / "skills/README.md").read_text())
            self.assertNotIn("obs-runtime-pinning", (dest / "skills/README.md").read_text())
            self.assertIn("skills/README.md", (dest / "AGENTS.md").read_text())
            self.assertIn("docs/ENGINEERING_GUIDE.md", (dest / "AGENTS.md").read_text())
            self.assertNotIn("original OBS 31.1.1", (dest / "AGENTS.md").read_text())
            self.assertEqual((dest / "build-aux/run-clang-format").read_bytes(),
                             (ROOT / "build-aux/.run-format.zsh").read_bytes())

    def test_features_compose_with_canonical_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest, "test-starter", "--feature", "solid-source",
                                 "--feature", "audio-gain", "--feature", "video-dim", "--feature", "native-dock",
                                 "--feature", "audio-analysis", "--feature", "async-video", "--feature", "async-video-filter", "--feature", "gpu-capture", "--feature", "gpu-worker-filter")
            self.assertEqual(result.returncode, 0, result.stderr)
            spec = json.loads((dest / "buildspec.json").read_text())
            self.assertEqual(spec["starter"], {"schemaVersion": 1,
                             "features": ["async-video", "async-video-filter", "audio-analysis", "audio-gain", "gpu-capture", "gpu-worker-filter", "native-dock", "solid-source", "video-dim"]})
            self.assertIn("GpuWorker.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("GpuCapture.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("AsyncVideoFilter.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("AsyncVideo.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("AudioAnalysis.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("AudioGain.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("SolidSource.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("VideoDim.Name", (dest / "data/locale/en-US.ini").read_text())
            self.assertIn("NativeDock.Name", (dest / "data/locale/en-US.ini").read_text())

    def test_rejects_posix_child_test_target_name(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name in ("template-posix-child-test", "TEMPLATE-POSIX-CHILD-TEST"):
                with self.subTest(name=name):
                    dest = Path(tmp) / name
                    result = self.invoke(dest, name)
                    self.assertNotEqual(result.returncode, 0, result.stdout)
                    self.assertFalse(dest.exists())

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

    def test_metadata_contract_rejects_unsafe_expansion_and_windows_devices(self):
        with tempfile.TemporaryDirectory() as tmp:
            for i, (name, extra) in enumerate((("CON", ()), ("lpt1", ()), ("safe", ("--author", "${HOME}")),
                                ("safe", ("--author", "$(injected)")),
                                ("safe", ("--display-name", "A\x7fB")),
                                ("safe", ("--website", "https://user:password@example.com")),
                                ("safe", ("--website", "https://example.com/a b")),
                                ("safe", ("--bundle-id", "-bad.example")))):
                with self.subTest(name=name, extra=extra):
                    dest = Path(tmp) / f"created-{i}"
                    self.assertNotEqual(self.invoke(dest, name, *extra).returncode, 0)
                    self.assertFalse(dest.exists())

    def test_dangling_destination_symlink_is_not_followed(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            target = Path(tmp) / "unowned"
            try:
                dest.symlink_to(target, target_is_directory=True)
            except OSError as exc:
                if sys.platform == "win32" and getattr(exc, "winerror", None) == 1314:
                    self.skipTest("Windows symlink privilege not available")
                raise
            self.assertNotEqual(self.invoke(dest).returncode, 0)
            self.assertTrue(dest.is_symlink())
            self.assertFalse(target.exists())

    def test_failed_copy_does_not_publish_partial_project(self):
        spec = importlib.util.spec_from_file_location("starter_generator", GENERATOR)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            args = argparse.Namespace(destination=dest, name="safe", display_name="Test",
                                      author="Dev", email="dev@example.com", website="https://example.com",
                                      bundle_id="org.example.test", description="Native plugin", feature=[])
            original = module.shutil.copy2
            calls = 0
            def fail_second(src, target):
                nonlocal calls
                calls += 1
                if calls == 2:
                    raise OSError("simulated disk write failure")
                return original(src, target)
            with mock.patch.object(module.shutil, "copy2", side_effect=fail_second):
                with self.assertRaises(OSError):
                    module.generate(args)
            self.assertEqual(list(Path(tmp).iterdir()), [])

    def test_publication_race_preserves_existing_empty_directory(self):
        spec = importlib.util.spec_from_file_location("starter_generator", GENERATOR)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            args = argparse.Namespace(destination=dest, name="safe", display_name="Test",
                                      author="Dev", email="dev@example.com", website="https://example.com",
                                      bundle_id="org.example.test", description="Native plugin", feature=[])
            publish = module.publish_new_directory
            def competitor(stage, target):
                target.mkdir()
                return publish(stage, target)
            with mock.patch.object(module, "publish_new_directory", side_effect=competitor):
                with self.assertRaises(OSError):
                    module.generate(args)
            self.assertTrue(dest.is_dir())
            self.assertEqual(list(dest.iterdir()), [])
            self.assertEqual(list(Path(tmp).iterdir()), [dest])

    def test_untracked_template_scan_reports_only_inherited_paths(self):
        spec = importlib.util.spec_from_file_location("starter_generator", GENERATOR)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        self.assertEqual(
            module.untracked_template_files([
                "", "notes.md", "build_local/x.so", "tests/new_probe.py",
                "tests/test_evals_consistency.py", "data/extra.ini", "CMakeLists.txt",
            ]),
            ["CMakeLists.txt", "data/extra.ini", "tests/new_probe.py"],
        )

    def test_version_and_unicode_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest, "sample-plugin", "--version", "2.4.19",
                                 "--display-name", "Échos & 音", "--description", "Audio vidéo")
            self.assertEqual(result.returncode, 0, result.stderr)
            spec = json.loads((dest / "buildspec.json").read_text(encoding="utf-8"))
            self.assertEqual(spec["version"], "2.4.19")
            self.assertEqual(spec["description"], "Audio vidéo")
            self.assertEqual(spec["displayName"], "Échos & 音")
            self.assertIn('Plugin.Name="Échos & 音"', (dest / "data/locale/en-US.ini").read_text(encoding="utf-8"))
            invalid = Path(tmp) / "invalid"
            self.assertNotEqual(self.invoke(invalid, "safe", "--version", "65536.0.0").returncode, 0)
            self.assertFalse(invalid.exists())

    def test_rejects_metadata_injection(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "created"
            result = self.invoke(dest, "safe", "--display-name", "Name\nPlugin.Description=bad")
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(dest.exists())


if __name__ == "__main__":
    unittest.main()
