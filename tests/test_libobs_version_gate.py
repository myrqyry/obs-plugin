"""Consistency checks for the libobs API version gate.

OBS rejects plugins compiled against a newer libobs major/minor, so the
version contract lives in buildspec.json (legacy pin), the external SDK
pin regex in cmake/common/external-sdk.cmake, and the README claims. This
test checks those sources stay aligned with CMake's derived floor without
duplicating the pin literals here.
"""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def major_minor(version: str) -> tuple[int, int]:
    parts = version.split(".")
    return int(parts[0]), int(parts[1])


def buildspec_obs_version() -> str:
    buildspec = json.loads((ROOT / "buildspec.json").read_text(encoding="utf-8"))
    return buildspec["dependencies"]["obs-studio"]["version"]


def external_sdk_versions() -> list[str]:
    text = (ROOT / "cmake/common/external-sdk.cmake").read_text(encoding="utf-8")
    line = next((l for l in text.splitlines() if "STARTER_EXTERNAL_SDK_VERSION MATCHES" in l), "")
    # The file escapes dots inside the CMake regex string.
    return re.findall(r"\d+\.\d+\.\d+", line.replace("\\", ""))


class LibobsVersionGate(unittest.TestCase):
    def test_floor_default_derives_from_buildspec_pin(self):
        pin = buildspec_obs_version()
        self.assertRegex(pin, r"^\d+\.\d+\.\d+$")
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(
            cmake,
            r'string\(JSON\s+_starter_buildspec_obs_version\s+GET\s+"\$\{buildspec\}"\s+dependencies\s+obs-studio\s+version\)',
            "CMake must read the obs-studio pin from buildspec.json",
        )
        self.assertRegex(
            cmake,
            r'set\(\s*STARTER_MIN_LIBOBS_API\s+"\$\{_starter_buildspec_obs_api\}"',
            "CMake floor default must derive from the buildspec obs-studio major.minor",
        )

    def test_strict_floor_option_and_exact_match_branch(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("STARTER_STRICT_LIBOBS_FLOOR", cmake)
        self.assertRegex(
            cmake,
            r"elseif\(\s*STARTER_STRICT_LIBOBS_FLOOR\s+AND\s+NOT\s+_starter_api_scaled\s+EQUAL\s+_starter_min_scaled",
            "strict floor mode must reject headers newer than the declared floor",
        )

    def test_external_sdk_pins_are_at_or_above_floor(self):
        pins = external_sdk_versions()
        self.assertGreaterEqual(len(pins), 1, "external-sdk.cmake must pin exact OBS versions")
        floor = major_minor(buildspec_obs_version())
        for pin in pins:
            self.assertGreaterEqual(major_minor(pin), floor,
                                    f"external SDK pin OBS {pin} is below the floor {floor}")

    def test_readme_qualification_matches_external_sdk_pins(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        if "Generated from the OBS starter." in readme:
            self.skipTest("generated project README does not carry starter qualification claims")
        match = re.search(r"\*\*Current qualification:\*\*(.*?)(?:\n\n|\Z)", readme, re.S)
        self.assertIsNotNone(match, "README must carry a Current qualification paragraph")
        claims = set(re.findall(r"\d+\.\d+\.\d+", match.group(1)))
        claims.discard(buildspec_obs_version())
        self.assertEqual(claims, set(external_sdk_versions()),
                         "README qualification versions must match the external SDK pins")


if __name__ == "__main__":
    unittest.main()
