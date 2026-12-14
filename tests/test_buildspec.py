"""Contract tests for the same validator used during generator publication and CMake configure."""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = json.loads((ROOT / "buildspec.json").read_text(encoding="utf-8"))
SCHEMA = json.loads((ROOT / "buildspec.schema.json").read_text(encoding="utf-8"))


def validate(path):
    return subprocess.run(["cmake", f"-DBUILDSPEC_FILE={path}", "-P",
                           str(ROOT / "scripts/validate-buildspec.cmake")],
                          capture_output=True, text=True, timeout=15)


class Buildspec(unittest.TestCase):
    def test_valid_manifest_and_schema_feature_registry(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "manifest.json"
            spec = copy.deepcopy(SPEC)
            spec["starter"]["features"] = SCHEMA["properties"]["starter"]["properties"]["features"]["items"]["enum"]
            spec["version"] = "65535.0.1"
            spec["author"] = "Échos & 音"
            path.write_text(json.dumps(spec), encoding="utf-8")
            result = validate(path)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_bad_manifest_rejected(self):
        cases = [
            (("name",), "ALL_BUILD"), (("name",), "a" * 81),
            (("name",), "template-posix-child-test"), (("name",), "TEMPLATE-POSIX-CHILD-TEST"),
            (("displayName",), 123), (("description",), ""),
            (("author",), "${HOME}"), (("author",), "bad\x00hidden"),
            (("author",), "bad\x7f"), (("author",), "bad;other"),
            (("author",), 'bad"quote'), (("author",), "bad\\slash"),
            (("version",), "01.2.3"), (("version",), "65536.0.0"), (("version",), "1.2"),
            (("website",), "https://user@example.com"),
            (("email",), "wrong"),
            (("platformConfig", "macos", "bundleId"), "bad-.bundle"),
            (("dependencies", "obs-studio", "version"), "v/../../outside"),
            (("dependencies", "prebuilt", "baseUrl"), "http://example.com"),
            (("dependencies", "qt6", "hashes", "windows-x64"), "000"),
            (("dependencies", "qt6", "debugSymbols"), []),
            (("dependencies", "qt6", "revision"), {"macos": "../outside"}),
            (("starter", "features"), ["native-dock", "native-dock"]),
            (("starter", "features"), ["not-a-feature"]),
        ]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "manifest.json"
            for keys, value in cases:
                with self.subTest(keys=keys, value=value):
                    spec = copy.deepcopy(SPEC)
                    target = spec
                    for key in keys[:-1]:
                        target = target[key]
                    target[keys[-1]] = value
                    path.write_text(json.dumps(spec), encoding="utf-8")
                    result = validate(path)
                    self.assertNotEqual(result.returncode, 0, result.stdout)

    def test_hand_edited_manifest_fails_before_compiler_discovery(self):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            src = work / "src"
            subprocess.run([sys.executable, str(ROOT / "scripts/init-plugin.py"), str(src),
                            "--name", "metadata-probe", "--display-name", "Metadata probe",
                            "--author", "Developer", "--email", "dev@example.com",
                            "--website", "https://example.com", "--bundle-id", "org.example.metadata"],
                           check=True, capture_output=True, text=True)
            path = src / "buildspec.json"
            spec = json.loads(path.read_text(encoding="utf-8"))
            spec["author"] = "$(unsafe)"
            path.write_text(json.dumps(spec), encoding="utf-8")
            result = subprocess.run(["cmake", "-S", str(src), "-B", str(work / "build"), "-G", "Ninja"],
                                    capture_output=True, text=True, timeout=30)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("buildspec: unsafe metadata", result.stderr)
            self.assertNotIn("compiler identification", result.stdout)


if __name__ == "__main__":
    unittest.main()
