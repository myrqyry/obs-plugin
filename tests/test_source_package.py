"""Exercise actual CPack against synthetic private workspace state only."""
import os
import pathlib
import subprocess
import sys
import tarfile
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


class SourcePackagePrivacy(unittest.TestCase):
    def test_source_archive_excludes_ignored_workspace_state(self):
        with tempfile.TemporaryDirectory(prefix="obs-source-privacy-") as tmp:
            work = pathlib.Path(tmp)
            src = work / "project"
            subprocess.run([
                sys.executable, str(ROOT / "scripts/init-plugin.py"), str(src),
                "--name", "privacy-probe", "--display-name", "Privacy Probe",
                "--author", "Developer", "--email", "dev@example.com",
                "--website", "https://example.com", "--bundle-id", "org.example.privacyprobe",
            ], check=True, capture_output=True)
            # Never use real secrets or inspect a live source archive.
            private = [".meristem/local/canary.txt", ".env", ".env.local",
                       ".deps/canary.txt", ".venv/canary.txt",
                       "build/canary.txt", "build_local/canary.txt",
                       "CMakeUserPresets.json", "scripts/__pycache__/canary.pyc",
                       "src/rust/pixels/target/canary.txt"]
            for name in private + [".meristem/PROJECT.md"]:
                p = src / name
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_text("SYNTHETIC_SOURCE_PACKAGE_CANARY")
            build = work / "build"
            args = ["cmake", "-S", str(src), "-B", str(build), "-G", "Ninja"]
            sdk = os.environ.get("OBS_TEMPLATE_LIBOBS_DIR")
            if sdk:
                args.append(f"-Dlibobs_DIR={sdk}")
            subprocess.run(args, check=True, capture_output=True)
            subprocess.run(["cpack", "--config", str(build / "CPackSourceConfig.cmake"),
                            "-B", str(work / "packages")],
                           cwd=build, check=True, capture_output=True)
            archives = list((work / "packages").glob("*.tar.xz")) + list((src / "release").glob("*.tar.xz"))
            self.assertEqual(len(archives), 1)
            with tarfile.open(archives[0]) as archive:
                names = {str(pathlib.PurePosixPath(*pathlib.PurePosixPath(n).parts[1:]))
                         for n in archive.getnames()}
            self.assertIn(".meristem/PROJECT.md", names)
            self.assertIn("src/plugin-main.c", names)
            self.assertIn("src/rust/pixels/src/lib.rs", names)
            self.assertIn("src/rust/pixels/Cargo.lock", names)
            self.assertEqual(set(private) & names, set(), "Private canaries leaked into CPack")


if __name__ == "__main__":
    unittest.main()
