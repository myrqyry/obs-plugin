"""Consistency checks for the libobs API version gate.

OBS rejects plugins compiled against a newer libobs major/minor, so the
CMake floor (STARTER_MIN_LIBOBS_API), the legacy buildspec pin and the
README qualification claims must tell one story. This test guards against
silent drift between them; it does not configure or compile anything.
"""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# Newest OBS versions the starter claims qualification against, as written
# in the README "Current qualification" paragraph.
README_QUALIFIED = ("32.2.0", "33.0.3")
# Legacy upstream path retained by AGENTS.md invariant.
LEGACY_PIN = "31.1.1"


def major_minor(version: str) -> tuple[int, int]:
    parts = version.split(".")
    return int(parts[0]), int(parts[1])


class LibobsVersionGate(unittest.TestCase):
    def _cmake_floor(self) -> str:
        text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        match = re.search(r'STARTER_MIN_LIBOBS_API\s+"([0-9]+\.[0-9]+)"', text)
        self.assertIsNotNone(match, "CMakeLists.txt must declare STARTER_MIN_LIBOBS_API")
        return match.group(1)

    def test_floor_matches_legacy_buildspec_pin(self):
        buildspec = json.loads((ROOT / "buildspec.json").read_text(encoding="utf-8"))
        pin = buildspec["dependencies"]["obs-studio"]["version"]
        self.assertEqual(pin, LEGACY_PIN)
        self.assertEqual(self._cmake_floor(), ".".join(str(p) for p in major_minor(pin)),
                         "CMake floor must equal the legacy buildspec major.minor")

    def test_strict_floor_option_exists(self):
        text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("STARTER_STRICT_LIBOBS_FLOOR", text)

    def test_readme_qualification_is_at_or_above_floor(self):
        floor = major_minor(self._cmake_floor())
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        if "Generated from the OBS starter." in readme:
            self.skipTest("generated project README does not carry starter qualification claims")
        match = re.search(r"\*\*Current qualification:\*\*([^\n]*)", readme)
        self.assertIsNotNone(match, "README must carry a Current qualification paragraph")
        claims = re.findall(r"\d+\.\d+\.\d+", match.group(1))
        self.assertEqual(tuple(claims), README_QUALIFIED)
        for claim in claims:
            self.assertGreaterEqual(major_minor(claim), floor,
                                    f"README claims OBS {claim}, below the CMake floor {floor}")

    def test_external_sdk_pins_are_qualified_versions(self):
        text = (ROOT / "cmake/common/external-sdk.cmake").read_text(encoding="utf-8")
        for version in README_QUALIFIED:
            escaped = version.replace(".", r"\\.")
            self.assertIn(escaped, text,
                          f"external-sdk.cmake must exact-pin qualified OBS {version}")


if __name__ == "__main__":
    unittest.main()
