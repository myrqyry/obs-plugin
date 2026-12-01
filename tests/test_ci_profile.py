"""Exercise hosted starter qualification selection without running the SDK matrix."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOOK = ROOT / ".github/scripts/ci-project.sh"


class SharedProfile(unittest.TestCase):
    def select(self, inputs, hosted=True, event_name="workflow_dispatch", **env):
        with tempfile.TemporaryDirectory() as work:
            event = Path(work) / "event.json"
            event.write_text(json.dumps({"inputs": inputs}))
            environment = {**os.environ, "GITHUB_ACTIONS": "true" if hosted else "false",
                           "GITHUB_EVENT_NAME": event_name, "GITHUB_EVENT_PATH": str(event), "CI_ROOT": str(ROOT),
                           "OBS_TEMPLATE_MATRIX_FOCUS": "", "OBS_TEMPLATE_RUST_PIXELS": "0", **env}
            return subprocess.run(["bash", "-c", 'source "$CI_ROOT/.github/scripts/ci-project.sh"; ci_select_profile && printf "%s|%s\\n" "$OBS_TEMPLATE_MATRIX_FOCUS" "$OBS_TEMPLATE_RUST_PIXELS"'],
                                  env=environment, capture_output=True, text=True)

    def test_default_and_explicit_hosted_options(self):
        self.assertEqual(self.select({}).stdout.strip(), "pairwise|0")
        self.assertEqual(self.select({"linux-feature-focus":"all", "linux-rust-pixels":"true"}).stdout.strip(), "all|1")
        self.assertEqual(self.select({"linux-feature-focus":"native-dock", "linux-rust-pixels":True}).stdout.strip(), "native-dock|1")

    def test_invalid_profile_refuses(self):
        self.assertNotEqual(self.select({"linux-feature-focus":"unknown"}).returncode, 0)
        self.assertNotEqual(self.select({"linux-rust-pixels":"maybe"}).returncode, 0)
        self.assertNotEqual(self.select({"linux-rust-pixels":1}).returncode, 0)
        self.assertEqual(self.select({}, event_name="push").stdout.strip(), "pairwise|0")
        self.assertEqual(self.select({"linux-feature-focus":"all","linux-rust-pixels":True}, event_name="pull_request").stdout.strip(), "pairwise|0")
        self.assertNotEqual(self.select({}, event_name="schedule").returncode, 0)

    def test_local_caller_preserves_explicit_environment(self):
        result = self.select({"linux-feature-focus":"unknown"}, hosted=False,
                             OBS_TEMPLATE_MATRIX_FOCUS="audio-gain", OBS_TEMPLATE_RUST_PIXELS="1")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "audio-gain|1")

    def test_opt_in_toolchain_location_survives_isolated_home(self):
        with tempfile.TemporaryDirectory() as work:
            home = Path(work) / "home"
            toolchain = home / ".rustup"
            toolchain.mkdir(parents=True)
            isolated = Path(work) / "isolated"
            isolated.mkdir()
            env = {**os.environ, "HOME": str(home), "RUSTUP_HOME": "",
                   "OBS_TEMPLATE_RUST_PIXELS": "1", "CI_ROOT": str(ROOT),
                   "ISOLATED": str(isolated)}
            result = subprocess.run(["bash", "-ec", 'source "$CI_ROOT/.github/scripts/ci-project.sh"; ci_preserve_rust_home; export HOME="$ISOLATED"; printf "%s|%s" "$RUSTUP_HOME" "$HOME"'],
                                    env=env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout, f"{toolchain}|{isolated}")
            env["OBS_TEMPLATE_RUST_PIXELS"] = "0"
            default = subprocess.run(["bash", "-ec", 'source "$CI_ROOT/.github/scripts/ci-project.sh"; ci_preserve_rust_home; printf "%s" "$RUSTUP_HOME"'],
                                     env=env, capture_output=True, text=True)
            self.assertEqual(default.returncode, 0, default.stderr)
            self.assertEqual(default.stdout, "")


if __name__ == "__main__":
    unittest.main()
