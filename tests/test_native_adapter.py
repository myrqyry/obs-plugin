"""Local fixture tests of the exact pinned native caller contract (not native compilation)."""
import json
import os
from pathlib import Path
import plistlib
import sys
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ENGINE = Path(os.environ["OBS_CI_ENGINE_ROOT"])
sys.path.insert(0, str(ENGINE / "scripts"))
import native_caller as caller
import native_sdk as sdk

def load():
    return caller.load_hook(ROOT)

class NativeAdapter(unittest.TestCase):
    def test_configure_requires_exact_sdk_and_no_release_packaging(self):
        hook = load()
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            has_dock = "native-dock" in json.loads((ROOT / "buildspec.json").read_text())["starter"]["features"]
            for version in ("32.2.0", "33.0.3"):
                release = sdk.sdk_pin(version)["dependencies"]
                deps = work / ("obs-studio-" + version) / ".deps"
                for target in ("windows-x64", "macos-arm64", "macos-x86_64"):
                    arch = "x64" if target == "windows-x64" else "universal"
                    (deps / f"obs-deps-{release}-{arch}").mkdir(parents=True, exist_ok=True)
                    qt = deps / f"obs-deps-qt6-{release}-{arch}" / "lib/cmake/Qt6"
                    qt.mkdir(parents=True, exist_ok=True)
                    (qt / "Qt6Config.cmake").touch()
                    args = caller.configure_args(hook, ROOT, work, target, version)
                    self.assertIn("-DSTARTER_EXTERNAL_SDK_VERSION=" + version, args)
                    self.assertIn("-DSTARTER_SHARED_PACKAGE=ON", args)
                    self.assertIn("-DENABLE_TESTS=OFF", args)
                    self.assertIn("-DSTARTER_ENABLE_PORTABLE_TESTS=ON", args)
                    self.assertEqual("-DQt6_DIR=" + qt.as_posix() in args, has_dock)
            with self.assertRaises(ValueError):
                hook.configure(ROOT, work, "linux-x86_64", "32.2.0")

    def test_native_stage_rejects_missing_required_test(self):
        hook = load()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            installed, stage = root / "installed", root / "stage"
            self.fixture(installed, hook, "windows-x64")
            (root / "build").mkdir()
            with self.assertRaises(subprocess.CalledProcessError):
                hook.stage(ROOT, installed, stage, "windows-x64", "32.2.0")
            self.assertFalse(stage.exists())

    def test_native_stage_rejects_disabled_required_test(self):
        hook = load()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            installed, stage = root / "installed", root / "stage"
            self.fixture(installed, hook, "windows-x64")
            build = root / "build"
            build.mkdir()
            (build / "CTestTestfile.cmake").write_text(
                'add_test(runtime-primitives "${CMAKE_COMMAND}" -E true)\n'
                'set_tests_properties(runtime-primitives PROPERTIES DISABLED TRUE)\n')
            with self.assertRaises((ValueError, subprocess.CalledProcessError)):
                hook.stage(ROOT, installed, stage, "windows-x64", "32.2.0")
            self.assertFalse(stage.exists())

    def test_native_only_selection_uses_pinned_planner_without_linux_collector(self):
        workflow = (ROOT / ".github/workflows/shared-ci.yml").read_text()
        expression = "collect-qualification: ${{ inputs.targets == '' || contains(inputs.targets, 'linux-x86_64') }}"
        # Exercise the pinned planner itself; a constant true collector
        # rejects native-only jobs before they reach the caller.
        engine_workflow = (ENGINE / ".github/workflows/build.yml").read_text()
        block = engine_workflow.split("python3 - <<'PYTHON'\n", 1)[1].split("\n          PYTHON", 1)[0]
        import textwrap
        plan = textwrap.dedent(block)
        for profile, targets, count in (("full", "windows-x64,macos-arm64,macos-x86_64", 6),
                                        ("full", "", 8), ("linux", "", 2),
                                        ("full", "linux-x86_64,windows-x64", 4)):
            with self.subTest(profile=profile, targets=targets), tempfile.TemporaryDirectory() as tmp:
                output = Path(tmp) / "output"
                collect = (not targets or "linux-x86_64" in targets) if expression in workflow else True
                env = {**os.environ, "PROFILE": profile, "TARGETS": targets, "OBS_VERSIONS": "",
                       "DRIVER": "caller", "SOURCE_PACKAGE": "false", "MODULE": "example",
                       "PUBLIC_NAME": "example", "MINIMUM_TESTS": "5",
                       "ENGINE_REVISION": "a" * 40, "COLLECT_QUALIFICATION": str(collect).lower(),
                       "UPLOAD_ARTIFACTS": "true", "GITHUB_OUTPUT": str(output)}
                result = subprocess.run([sys.executable, "-c", plan], env=env, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                matrix = json.loads(output.read_text().splitlines()[0].split("=", 1)[1])
                self.assertEqual(len(matrix["include"]), count)
        self.assertIn(expression, workflow)

    def fixture(self, installed, hook, target):
        module = hook.MODULE
        if target == "windows-x64":
            root = installed / module
            binary = root / "bin/64bit" / (module + ".dll")
            data = root / "data"
        else:
            root = installed / (module + ".plugin") / "Contents"
            binary = root / "MacOS" / module
            data = root / "Resources"
            root.mkdir(parents=True)
            (root / "Info.plist").write_bytes(plistlib.dumps({
                "CFBundleExecutable": module, "CFBundlePackageType": "BNDL",
                "CFBundleIdentifier": json.loads((ROOT / "buildspec.json").read_text())["platformConfig"]["macos"]["bundleId"],
            }))
        binary.parent.mkdir(parents=True)
        binary.write_bytes(b"synthetic module, not native code")
        binary.chmod(0o755)
        for path in (ROOT / "data").rglob("*"):
            if path.is_file():
                dest = data / path.relative_to(ROOT / "data")
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(path.read_bytes())
        return binary, data

    def test_all_six_layouts_exact_resources_and_no_duplicate_module(self):
        hook = load()
        for target in ("windows-x64", "macos-arm64", "macos-x86_64"):
            for version in ("32.2.0", "33.0.3"):
                with self.subTest(target=target, version=version), tempfile.TemporaryDirectory() as tmp:
                    work = Path(tmp)
                    installed, stage = work / "installed", work / "stage"
                    binary, data = self.fixture(installed, hook, target)
                    actual = hook.stage_payload(ROOT, installed, stage, target, version)
                    expected, assets, notice = caller.layout(stage, hook.MODULE, target, version)
                    self.assertEqual(actual, expected)
                    self.assertEqual(expected.read_bytes(), binary.read_bytes())
                    self.assertEqual(notice.read_bytes(), (ROOT / "LICENSE").read_bytes())
                    self.assertEqual((assets / "locale/en-US.ini").read_bytes(), (data / "locale/en-US.ini").read_bytes())
                    self.assertEqual(sum(1 for p in stage.rglob(binary.name) if p.is_file()), 1)
                    self.assertFalse(any(stage.rglob("*.pdb")))

    def test_refuses_missing_changed_extra_or_linked_payload(self):
        hook = load()
        for kind in ("missing", "changed", "extra", "extra-root", "link"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as tmp:
                work = Path(tmp)
                installed, stage = work / "installed", work / "stage"
                binary, data = self.fixture(installed, hook, "windows-x64")
                locale = data / "locale/en-US.ini"
                if kind == "missing":
                    locale.unlink()
                elif kind == "changed":
                    locale.write_bytes(b"modified")
                elif kind == "extra":
                    (data / "surprise.txt").write_bytes(b"extra")
                elif kind == "extra-root":
                    (installed / "other.dll").write_bytes(b"extra")
                else:
                    locale.unlink()
                    try:
                        locale.symlink_to(ROOT / "data/locale/en-US.ini")
                    except OSError as e:
                        if os.name == "nt" and getattr(e, "winerror", None) == 1314:
                            continue
                        raise
                with self.assertRaises(ValueError):
                    hook.stage_payload(ROOT, installed, stage, "windows-x64", "33.0.3")
                self.assertFalse(stage.exists())

if __name__ == "__main__":
    unittest.main()
