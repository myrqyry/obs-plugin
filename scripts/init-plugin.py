#!/usr/bin/env python3
"""Create a new plugin from the tracked starter; never modify the source."""
import argparse
import ctypes
import os
import sys
import tempfile
import unicodedata
import json
from pathlib import Path
import re
import shutil
import subprocess
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
ROOT_FILES = {".clang-format", ".gersemirc", ".gitignore", "CMakeLists.txt",
              "CMakePresets.json", "LICENSE", "README.md", "buildspec.json", "buildspec.schema.json",
              "docs/ENGINEERING_GUIDE.md"}
ROOT_DIRS = {".github", "build-aux", "cmake", "data", "src", "tests", "scripts"}
# Only portable guidance is inherited. A template-only skill or local
# working file must not silently enter every new plugin.
PORTABLE_SKILLS = ("obs-module-lifecycle", "obs-gpu-filter", "obs-realtime-worker",
                   "obs-native-dock", "obs-optional-interop", "obs-plugin-qualification", "obs-visual-showcase")
ROOT_FILES.update({"skills/README.md", *(f"skills/{name}/SKILL.md" for name in PORTABLE_SKILLS)})
# Template-only tests reference files that are not inherited (for example
# skills/EVALS.md); keep them out of generated projects explicitly.
TEMPLATE_ONLY_PATHS = {"tests/test_evals_consistency.py"}
FEATURES = tuple(json.loads((ROOT / "buildspec.schema.json").read_text(encoding="utf-8"))
                 ["properties"]["starter"]["properties"]["features"]["items"]["enum"])
RESERVED = {"all", "clean", "help", "install", "test", "package",
            "package_source", "edit_cache", "rebuild_cache", "plugin-support",
            "all_build", "zero_check", "run_tests",
            "template-logging-test", "template-module-test", "template-dock-test", "template-dock-host-probe", "template-runtime-test", "template-runtime-obs-test", "template-onnx-test", "template-posix-child-test",
            "starter-rust-pixels", "starter-rust-pixels-build", "starter-rust-pixels-test-build"}


def single_line(value):
    if (not value or value != value.strip() or len(value.encode("utf-8")) > 1024
            or any(unicodedata.category(c) in ("Cc", "Cf", "Cs", "Zl", "Zp")
                   or c in '"\\;$`' for c in value)):
        raise ValueError("Metadata must be a safe nonempty single line")
    return value


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate JSON key: {key!r}")
        result[key] = value
    return result


def untracked_template_files(paths):
    """Inherited template paths that would be copied if they were tracked."""
    skipped = []
    for name in paths:
        if not name or name in TEMPLATE_ONLY_PATHS:
            continue
        path = Path(name)
        if path.parts[0] in ROOT_DIRS or name in ROOT_FILES:
            skipped.append(name)
    return sorted(skipped)


def publish_new_directory(source, destination):
    """Same-filesystem publication without replacing an existing path."""
    if os.name == "nt":
        os.rename(source, destination)  # Windows rename refuses an existing destination.
        return
    libc = ctypes.CDLL(None, use_errno=True)
    if sys.platform.startswith("linux"):
        rename = getattr(libc, "renameat2", None)
        if rename is None:
            raise OSError("Atomic no-replace rename is unavailable")
        rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
        rename.restype = ctypes.c_int
        result = rename(-100, os.fsencode(source), -100, os.fsencode(destination), 1)
    elif sys.platform == "darwin":
        rename = getattr(libc, "renamex_np", None)
        if rename is None:
            raise OSError("Atomic no-replace rename is unavailable")
        rename.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint]
        rename.restype = ctypes.c_int
        result = rename(os.fsencode(source), os.fsencode(destination), 4)
    else:
        raise OSError("Atomic no-replace publication is unsupported on this platform")
    if result:
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error), str(destination))


def generate(args):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,79}", args.name) or args.name.lower() in RESERVED or re.fullmatch(r"(?i:con|prn|aux|nul|com[0-9]|lpt[0-9])", args.name):
        raise ValueError("Invalid or reserved module name")
    for field in ("display_name", "author", "email", "website", "bundle_id", "description"):
        single_line(getattr(args, field))
    if not re.fullmatch(r"[^@\s]+@[^@\s]+\.[^@\s]+", args.email):
        raise ValueError("Invalid email")
    url = urlsplit(args.website)
    _ = url.port  # Validate a supplied port rather than accepting malformed authority.
    if (url.scheme not in ("https", "http") or not url.hostname or url.username is not None
            or url.password is not None or any(c.isspace() for c in args.website)):
        raise ValueError("Website must be an HTTP(S) URL")
    if not re.fullmatch(r"[A-Za-z0-9]+(?:[A-Za-z0-9-]*[A-Za-z0-9])?(?:\.[A-Za-z0-9]+(?:[A-Za-z0-9-]*[A-Za-z0-9])?)+", args.bundle_id):
        raise ValueError("Invalid reverse-DNS bundle identifier")
    if len(set(args.feature)) != len(args.feature):
        raise ValueError("Duplicate starter feature")
    dest = args.destination.parent.resolve(strict=True) / args.destination.name
    if dest == ROOT or ROOT in dest.parents or os.path.lexists(dest):
        raise ValueError("Choose a new directory outside this template")
    spec = json.loads((ROOT / "buildspec.json").read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    previous = spec["name"]
    spec["starter"] = {"schemaVersion": 1, "features": sorted(args.feature)}
    spec.update(name=args.name, displayName=args.display_name, author=args.author,
                email=args.email, website=args.website, description=args.description)
    if getattr(args, "version", None) is not None:
        spec["version"] = args.version
    spec["platformConfig"]["macos"]["bundleId"] = args.bundle_id
    files = subprocess.check_output(["git", "-C", str(ROOT), "ls-files", "-z"]).decode().split("\0")
    untracked = subprocess.check_output(
        ["git", "-C", str(ROOT), "ls-files", "--others", "--exclude-standard", "-z"]
    ).decode().split("\0")
    skipped_untracked = untracked_template_files(untracked)
    if skipped_untracked:
        print("warning: untracked template files are not inherited: " + ", ".join(skipped_untracked),
              file=sys.stderr)
    paths = {}
    for name in files:
        if not name:
            continue
        path = Path(name)
        if path.parts[0] not in ROOT_DIRS and name not in ROOT_FILES:
            continue
        if name in TEMPLATE_ONLY_PATHS:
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
    with tempfile.TemporaryDirectory(prefix=".obs-starter-", dir=dest.parent) as temporary:
        stage = Path(temporary) / "project"
        stage.mkdir()
        manifest = stage / "buildspec.json"
        manifest.write_text(json.dumps(spec, indent=4, ensure_ascii=False) + "\n", encoding="utf-8")
        subprocess.run(["cmake", f"-DBUILDSPEC_FILE={manifest}", "-P",
                        str(ROOT / "scripts/validate-buildspec.cmake")],
                       check=True, stdout=subprocess.DEVNULL)
        for path, src in paths.items():
            target = stage / path
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, target)
        index = stage / "skills/README.md"
        index_text = index.read_text()
        index.write_text(re.sub(r"<!-- starter-only:begin -->.*?<!-- starter-only:end -->\n?",
                                "", index_text, flags=re.DOTALL).rstrip() + "\n")
        (stage / "buildspec.json").write_text(json.dumps(spec, indent=4, ensure_ascii=False) + "\n", encoding="utf-8")
        locale = stage / "data/locale/en-US.ini"
        labels = [line for line in locale.read_text(encoding="utf-8").splitlines()
                  if not line.startswith(("Plugin.Name=", "Plugin.Description="))]
        locale.write_text(f'Plugin.Name="{args.display_name}"\nPlugin.Description="{args.description}"\n'
                          + "\n".join(labels) + "\n", encoding="utf-8")
        (stage / ".github/workflows/shared-ci.yml").write_text(
            text.replace(marker, f"      module: {args.name}\n"))
        (stage / "README.md").write_text(
            f"# {args.display_name}\n\n{args.description}\n\n"
            "Generated from the OBS starter. See the template's development guide at "
            "https://github.com/myrqyry/obs-plugin.\n\n"
            "Build: `cmake --preset ubuntu-x86_64 -DENABLE_TESTS=ON`; "
            "`cmake --build --preset ubuntu-x86_64`; "
            "`xvfb-run -a ctest --test-dir build_x86_64 --output-on-failure`.\n"
            "Run Shared OBS starter qualification manually (Linux by default; full profile opts into native compile/package qualification).\n"
            f"Selected starter features: {', '.join(sorted(args.feature)) or 'none'}.\n" +
            ("Starter GPU Worker Filter captures rendered SDR frames, processes owned bytes and uploads fresh results. "
             "Falls back to live input when stale; see the engineering guide for temporal and graphics limits.\n"
             if "gpu-worker-filter" in args.feature else "") +
            ("Starter GPU Capture samples rendered SDR sources into owned CPU frames for worker diagnostics. "
             "Attach as a video filter; deferred GPU maps may still wait on the driver. See the engineering guide.\n"
             if "gpu-capture" in args.feature else "") +
            ("Starter Async Video Filter performs worker desaturation with one-input-frame delay and exact raw fallback. "
             "Attach to an asynchronous source; see the guide for format and ownership limits.\n"
             if "async-video-filter" in args.feature else "") +
            ("Starter Async Video is a worker-generated animated RGBA input with configurable resolution, color and rate. "
             "See the engineering guide for frame ownership and the versioned status proc.\n"
             if "async-video" in args.feature else "") +
            ("Starter Audio Analysis is an unchanged-audio block meter. Attach the filter, then use Refresh analysis in its properties. "
             "See the engineering guide and src/features/audio-analysis.cpp for the versioned proc.\n"
             if "audio-analysis" in args.feature else "") +
            ("Native dock requires Qt6 Widgets and the matching obs-frontend-api SDK. "
             "Open the Scene Inspector from OBS Docks; OBS owns visibility and layout.\n"
             if "native-dock" in args.feature else "") +
            "Feature manifest: buildspec.json (starter.schemaVersion and starter.features). "
            "Keep registered source IDs stable after publishing.\n"
            "Optional Linux x86_64 Rust SIMD pixel core: configure with `-DSTARTER_ENABLE_RUST_PIXELS=ON` (requires installed Rust 1.93.1); default C++ needs no Rust.\n"
            "Engineering guidance: [native OBS guide](docs/ENGINEERING_GUIDE.md).\n"
            "License: see LICENSE.\n", encoding="utf-8")
        (stage / "AGENTS.md").write_text(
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
        publish_new_directory(stage, dest)
    print(dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    for field in ("name", "display-name", "author", "email", "website", "bundle-id"):
        parser.add_argument("--" + field, required=True)
    parser.add_argument("--description", default="Native OBS plugin")
    parser.add_argument("--version", help="Override the starter version (three numeric components)")
    parser.add_argument("--feature", choices=FEATURES, action="append", default=[],
                        help="Repeat to compose optional native features")
    args = parser.parse_args()
    try:
        generate(args)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
