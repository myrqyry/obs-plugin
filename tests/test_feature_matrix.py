"""Linux real-SDK generation, registration, callback and staged-module checks."""
import itertools
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def run(*args, env=None, cwd=None):
    result = subprocess.run(args, env=env, cwd=cwd, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=120)
    if result.returncode:
        raise AssertionError(f"{args} failed ({result.returncode}):\n{result.stdout}")
    return result.stdout


def generate(dest, module, features):
    run(sys.executable, str(ROOT / "scripts/init-plugin.py"), str(dest),
        "--name", module, "--display-name", "Feature Matrix Probe",
        "--author", "Developer", "--email", "dev@example.com",
        "--website", "https://example.com", "--bundle-id", "org.example.featureprobe",
        *(arg for feature in features for arg in ("--feature", feature)))


def sdk_prefix():
    package = os.environ.get("OBS_TEMPLATE_LIBOBS_DIR")
    if not package:
        return None
    path = Path(package).resolve()
    for candidate in (path.parents[2], path.parents[3]):
        if (candidate / "share/obs/libobs/default.effect").is_file():
            return candidate
    raise ValueError(f"Selected SDK has no matching libobs graphics assets: {path}")


def configure(src, build):
    args = ["cmake", "-S", str(src), "-B", str(build), "-G", "Ninja",
            "-DENABLE_TESTS=ON", "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_INSTALL_LIBDIR=lib", "-DCMAKE_INSTALL_DATAROOTDIR=share"]
    if os.environ.get("OBS_TEMPLATE_RUST_PIXELS") == "1":
        args.append("-DSTARTER_ENABLE_RUST_PIXELS=ON")
    if os.environ.get("OBS_TEMPLATE_LIBOBS_DIR"):
        args.append("-Dlibobs_DIR=" + os.environ["OBS_TEMPLATE_LIBOBS_DIR"])
        args.append("-DSTARTER_TEST_SDK_PREFIX=" + str(sdk_prefix()))
    return args


def plan_configurations(available, focus="pairwise"):
    """Bounded binary pair coverage with explicit singleton/omission anchors.

    For every feature pair, empty/full witness 00/11 and the singletons
    witness 10/01. Complements add isolation of each absent feature in
    the fully composed plugin. This is coverage, not proof of higher
    order interactions; explicit feature focus and exhaustive remain.
    """
    available = tuple(available)
    if focus == "all":
        return itertools.chain.from_iterable(itertools.combinations(available, size)
                                              for size in range(len(available) + 1))
    selected = {(), available}
    if focus in ("", "pairwise"):
        selected.update((f,) for f in available)
        selected.update(tuple(f for f in available if f != absent) for absent in available)
    elif focus in available:
        selected.add((focus,))
        selected.add(tuple(f for f in available if f != focus))
        selected.update(tuple(f for f in available if f in (focus, other))
                        for other in available if other != focus)
    else:
        raise ValueError(f"Unknown feature matrix profile: {focus}")
    return sorted(selected, key=lambda value: (len(value), value))


class FeatureMatrix(unittest.TestCase):
    def test_composable_native_features(self):
        available = tuple(json.loads((ROOT / "buildspec.schema.json").read_text(encoding="utf-8"))
                          ["properties"]["starter"]["properties"]["features"]["items"]["enum"])
        focus = os.environ.get("OBS_TEMPLATE_MATRIX_FOCUS") or "pairwise"
        configurations = plan_configurations(available, focus)
        if focus == "all":
            print(f"Exhaustive matrix: {2 ** len(available)} configurations", flush=True)
        else:
            print(f"{focus} matrix: {len(configurations)} configurations; not exhaustive", flush=True)
        for features in configurations:
            with self.subTest(features=features), tempfile.TemporaryDirectory(prefix="obs-starter-features-") as tmp:
                work = Path(tmp)
                src, build, installed = work / "src", work / "build", work / "installed"
                module = "starter-feature-probe"
                generate(src, module, features)
                run(*configure(src, build))
                run("cmake", "--build", str(build), "--parallel", "2")
                commands = json.loads((build / "compile_commands.json").read_text())
                compiled = {Path(entry["file"]).stem for entry in commands
                            if Path(entry["file"]).parent.name == "features"}
                self.assertEqual(compiled, set(features))
                dynamic = run("readelf", "-d", str(build / f"{module}.so"))
                rust = os.environ.get("OBS_TEMPLATE_RUST_PIXELS") == "1"
                consumer = bool(set(features) & {"gpu-capture", "gpu-worker-filter", "async-video-filter"})
                symbols = run("nm", "--defined-only", str(build / f"{module}.so"))
                exports = run("nm", "-D", "--defined-only", str(build / f"{module}.so"))
                self.assertEqual("starter_pixels_backend_v1" in symbols, rust and consumer)
                self.assertNotIn("starter_pixels_", exports)
                for dependency in ("libQt6Widgets.so", "libobs-frontend-api.so"):
                    self.assertEqual(dependency in dynamic, "native-dock" in features,
                                     f"Unexpected direct dependency {dependency}")
                env = {**os.environ, "HOME": str(work), "XDG_CONFIG_HOME": str(work / "config"),
                       "XDG_DATA_HOME": str(work / "data"), "XDG_CACHE_HOME": str(work / "cache"),
                       "LIBGL_ALWAYS_SOFTWARE": "1", "MESA_SHADER_CACHE_DISABLE": "true"}
                output = run("xvfb-run", "-a", "ctest", "--test-dir", str(build),
                             "--output-on-failure", "--no-tests=error", "-V", env=env)
                self.assertIn("100% tests passed", output)
                self.assertIn("Runtime primitives: PASS", output)
                self.assertEqual("Rust pixel ABI: PASS" in output, rust)
                self.assertEqual("rust-pixel-kernels" in output, rust)
                self.assertIn("Audio block analysis: PASS", output)
                self.assertIn("Async frame processing: PASS", output)
                self.assertIn("Async concurrent frames: PASS", output)
                self.assertIn("Captured frame meter: PASS", output)
                self.assertIn("Pixel preprocessing: PASS", output)
                self.assertIn("Rendered frame processor: PASS", output)
                self.assertIn("Runtime OBS audio: PASS", output)
                self.assertEqual("Starter dock widget: PASS" in output, "native-dock" in features)
                run("cmake", "--install", str(build), "--prefix", str(installed))
                output = run("xvfb-run", "-a", str(build / "template-module-test"),
                             str(installed / "lib/obs-plugins" / f"{module}.so"),
                             str(installed / "share/obs/obs-plugins" / module), env=env, cwd=sdk_prefix())
                self.assertEqual("Rust pixel kernels:" in output, rust and consumer)
                for feature, marker in (("gpu-worker-filter", "Starter GPU worker filter: PASS"),
                                        ("gpu-capture", "Starter GPU capture: PASS"),
                                        ("async-video-filter", "Starter async video filter: PASS"),
                                        ("async-video", "Starter async video: PASS"),
                                        ("audio-analysis", "Starter audio analysis: PASS"),
                                        ("audio-gain", "Starter gain: PASS"),
                                        ("solid-source", "Starter solid source: PASS"),
                                        ("video-dim", "Starter video dim: PASS")):
                    self.assertEqual(marker in output, feature in features)
                self.assertEqual("Starter GPU worker output: PASS" in output, "gpu-worker-filter" in features)
                self.assertEqual("Starter GPU worker async chain: PASS" in output,
                                 "gpu-worker-filter" in features and "async-video" in features)
                self.assertEqual("Starter GPU tensor readback: PASS" in output, "gpu-capture" in features)
                if "gpu-capture" in features:
                    self.assertIn("Starter GPU tensor readback: PASS (" + ("Rust" if rust else "C++"), output)
                self.assertEqual("Starter GPU normal output: PASS" in output, "gpu-capture" in features)
                self.assertEqual("Starter GPU async chain: PASS" in output, "gpu-capture" in features and "async-video" in features)
                self.assertEqual("Starter GPU solid chain: PASS" in output, "gpu-capture" in features and "solid-source" in features)
                self.assertEqual("Starter GPU dim chain: PASS" in output, "gpu-capture" in features and "video-dim" in features)
                self.assertEqual("Starter async filter render: PASS" in output, "async-video-filter" in features)
                self.assertEqual("Starter async pipeline: PASS" in output,
                                 "async-video" in features and "async-video-filter" in features)
                if features == ("video-dim",):
                    data = installed / "share/obs/obs-plugins" / module
                    effect = data / "effects/starter-video-dim.effect"
                    effect.rename(effect.with_suffix(".disabled"))
                    output = run("xvfb-run", "-a", str(build / "template-module-test"),
                                 str(installed / "lib/obs-plugins" / f"{module}.so"),
                                 str(data), "--missing-video-dim-effect", env=env, cwd=sdk_prefix())
                    self.assertIn("Starter video dim: PASS (missing effect passthrough)", output)
                print(f"Qualified installed libobs configuration: {features or ('minimal',)}"
                      + (" + Qt widget test" if "native-dock" in features else ""), flush=True)

    def test_explicit_sdk_identity(self):
        package = os.environ.get("OBS_TEMPLATE_LIBOBS_DIR")
        if not package:
            self.skipTest("Explicit SDK identity requires an explicit OBS SDK")
        version_file = Path(package) / "libobsConfigVersion.cmake"
        actual = re.search(r'set\(PACKAGE_VERSION "([^"]+)"\)', version_file.read_text()).group(1)
        if actual not in ("32.2.0", "33.0.3"):
            self.skipTest("Not one of the two shared pinned SDKs")
        wrong = "33.0.3" if actual == "32.2.0" else "32.2.0"
        with tempfile.TemporaryDirectory(prefix="obs-starter-sdk-identity-") as tmp:
            work = Path(tmp)
            src = work / "src"
            generate(src, "starter-sdk-probe", ())
            run(*configure(src, work / "valid"), "-DSTARTER_EXTERNAL_SDK_VERSION=" + actual)
            for name, version, directory in (("mismatch", wrong, package),
                                              ("missing", actual, str(work / "absent"))):
                result = subprocess.run([*configure(src, work / name),
                    "-DSTARTER_EXTERNAL_SDK_VERSION=" + version, "-Dlibobs_DIR=" + directory],
                    capture_output=True, text=True, timeout=120)
                self.assertNotEqual(result.returncode, 0)
                self.assertRegex(result.stderr, r"requires libobs_DIR|requested version")
            self.assertFalse((src / ".deps").exists())

    def test_cmake_rejects_invalid_feature_manifests(self):
        invalid = ({"schemaVersion": 2, "features": []},
                   {"schemaVersion": 1, "features": "audio-gain"},
                   {"schemaVersion": 1, "features": ["audio-gain", "audio-gain"]},
                   {"schemaVersion": 1, "features": ["unknown"]},
                   {"schemaVersion": 1, "features": [True]})
        with tempfile.TemporaryDirectory(prefix="obs-starter-invalid-") as tmp:
            work = Path(tmp)
            src = work / "src"
            generate(src, "starter-invalid", ())
            manifest = src / "buildspec.json"
            spec = json.loads(manifest.read_text())
            for i, starter in enumerate(invalid):
                with self.subTest(starter=starter):
                    spec["starter"] = starter
                    manifest.write_text(json.dumps(spec))
                    result = subprocess.run(configure(src, work / f"build-{i}"),
                                            capture_output=True, text=True, timeout=120)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertRegex(result.stderr, r"starter schemaVersion|starter.features|starter feature")


if __name__ == "__main__":
    unittest.main()
