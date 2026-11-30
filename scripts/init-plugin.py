#!/usr/bin/env python3
"""Create a new plugin from the tracked starter; never modify the source."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
ROOT_FILES = {".clang-format", ".gersemirc", ".gitignore", "CMakeLists.txt",
              "CMakePresets.json", "LICENSE", "README.md", "buildspec.json",
              "docs/ENGINEERING_GUIDE.md"}
ROOT_DIRS = {".github", "build-aux", "cmake", "data", "src", "tests", "scripts"}
# Only portable guidance is inherited. A template-only skill or local
# working file must not silently enter every new plugin.
PORTABLE_SKILLS = ("obs-module-lifecycle", "obs-gpu-filter", "obs-realtime-worker",
                   "obs-native-dock", "obs-optional-interop", "obs-plugin-qualification")
ROOT_FILES.update({"skills/README.md", *(f"skills/{name}/SKILL.md" for name in PORTABLE_SKILLS)})
FEATURES = ("audio-gain", "native-dock", "solid-source", "video-dim")
RESERVED = {"all", "clean", "help", "install", "test", "package",
            "package_source", "edit_cache", "rebuild_cache", "plugin-support",
            "template-logging-test", "template-module-test", "template-dock-test", "template-dock-host-probe"}


def single_line(value):
    if not value or value != value.strip() or any(ord(c) < 32 or c in '"\\;' for c in value):
        raise ValueError("Metadata must be a nonempty single line without quotes, backslashes or semicolons")
    return value


def generate(args):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,79}", args.name) or args.name.lower() in RESERVED:
        raise ValueError("Invalid or reserved module name")
    for field in ("display_name", "author", "email", "website", "bundle_id", "description"):
        single_line(getattr(args, field))
    if not re.fullmatch(r"[^@\s]+@[^@\s]+\.[^@\s]+", args.email):
        raise ValueError("Invalid email")
    url = urlsplit(args.website)
    if url.scheme not in ("https", "http") or not url.hostname:
        raise ValueError("Website must be an HTTP(S) URL")
    if not re.fullmatch(r"[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+", args.bundle_id):
        raise ValueError("Invalid reverse-DNS bundle identifier")
    if len(set(args.feature)) != len(args.feature):
        raise ValueError("Duplicate starter feature")
    dest = args.destination.resolve()
    if dest == ROOT or ROOT in dest.parents or dest.exists():
        raise ValueError("Choose a new directory outside this template")
    spec = json.loads((ROOT / "buildspec.json").read_text())
    previous = spec["name"]
    spec["starter"] = {"schemaVersion": 1, "features": sorted(args.feature)}
    spec.update(name=args.name, displayName=args.display_name, author=args.author,
                email=args.email, website=args.website)
    spec["platformConfig"]["macos"]["bundleId"] = args.bundle_id
    files = subprocess.check_output(["git", "-C", str(ROOT), "ls-files", "-z"]).decode().split("\0")
    paths = {}
    for name in files:
        if not name:
            continue
        path = Path(name)
        if path.parts[0] not in ROOT_DIRS and name not in ROOT_FILES:
            continue
        src = ROOT / path
        # The upstream formatter aliases are symlinks on Unix and may be
        # plain link-target files on Windows. Materialize their shared script
        # as executable files; reject any other symbolic links.
        if name in {"build-aux/run-clang-format", "build-aux/run-gersemi", "build-aux/run-swift-format"}:
            formatter = ROOT / "build-aux/.run-format.zsh"
            if src.is_symlink():
                if src.resolve() != formatter:
                    raise ValueError(f"Unexpected formatter link: {name}")
            elif src.read_bytes() not in (b".run-format.zsh", formatter.read_bytes()):
                raise ValueError(f"Unexpected formatter alias: {name}")
            src = formatter
        if src.is_symlink() or not src.is_file() or not src.resolve().is_relative_to(ROOT):
            raise ValueError(f"Not a confined regular template file: {name}")
        paths[path] = src
    if not ROOT_FILES.issubset({p.as_posix() for p in paths}):
        raise ValueError("Incomplete tracked template")
    workflow = ROOT / ".github/workflows/shared-ci.yml"
    text = workflow.read_text()
    marker = f"      module: {previous}\n"
    if text.count(marker) != 1:
        raise ValueError("Shared workflow module does not match buildspec")
    dest.mkdir()
    for path, src in paths.items():
        target = dest / path
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, target)
    index = dest / "skills/README.md"
    index_text = index.read_text()
    index.write_text(re.sub(r"<!-- starter-only:begin -->.*?<!-- starter-only:end -->\n?",
                            "", index_text, flags=re.DOTALL).rstrip() + "\n")
    (dest / "buildspec.json").write_text(json.dumps(spec, indent=4, ensure_ascii=False) + "\n")
    locale = dest / "data/locale/en-US.ini"
    labels = [line for line in locale.read_text().splitlines()
              if not line.startswith(("Plugin.Name=", "Plugin.Description="))]
    locale.write_text(f'Plugin.Name="{args.display_name}"\nPlugin.Description="{args.description}"\n'
                      + "\n".join(labels) + "\n")
    (dest / ".github/workflows/shared-ci.yml").write_text(
        text.replace(marker, f"      module: {args.name}\n"))
    (dest / "README.md").write_text(
        f"# {args.display_name}\n\n{args.description}\n\n"
        "Generated from the OBS starter. See the template's development guide at "
        "https://github.com/myrqyry/obs-plugin.\n\n"
        "Build: `cmake --preset ubuntu-x86_64 -DENABLE_TESTS=ON`; "
        "`cmake --build --preset ubuntu-x86_64`; "
        "`xvfb-run -a ctest --test-dir build_x86_64 --output-on-failure`.\n"
        "Run Shared OBS starter qualification manually for Linux test artifacts.\n"
        f"Selected starter features: {', '.join(sorted(args.feature)) or 'none'}.\n" +
        ("Native dock requires Qt6 Widgets and the matching obs-frontend-api SDK. "
         "Open the Scene Inspector from OBS Docks; OBS owns visibility and layout.\n"
         if "native-dock" in args.feature else "") +
        "Feature manifest: buildspec.json (starter.schemaVersion and starter.features). "
        "Keep registered source IDs stable after publishing.\n"
        "Engineering guidance: [native OBS guide](docs/ENGINEERING_GUIDE.md).\n"
        "License: see LICENSE.\n")
    (dest / "AGENTS.md").write_text(
        "# Native OBS plugin\n\n"
        "Use skills/README.md to select the narrowest project-local SKILL.md. "
        "Before changing native code or CI, read the applicable sections of "
        "docs/ENGINEERING_GUIDE.md. Inspect the matching SDK headers, actual "
        "source and existing tests before applying a pattern.\n\n"
        "Keep source IDs and user settings stable. Test real callback behavior "
        "and the staged module, not just compilation. Preserve user assets "
        "and existing build contracts; use isolated test profiles.\n\n"
        "Use obs-plugin-ci for shared SDK and packaging mechanics; extend "
        "caller-specific verification for the actual features. Do not "
        "publish or replace a live OBS module merely because a build passes.\n")
    print(dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    for field in ("name", "display-name", "author", "email", "website", "bundle-id"):
        parser.add_argument("--" + field, required=True)
    parser.add_argument("--description", default="Native OBS plugin")
    parser.add_argument("--feature", choices=FEATURES, action="append", default=[],
                        help="Repeat to compose optional native features")
    args = parser.parse_args()
    try:
        generate(args)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
