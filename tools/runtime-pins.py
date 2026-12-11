#!/usr/bin/env python3
"""Pin existing starter runtime headers to committed bytes, or audit their pins.

Only explicitly selected consumer headers can be changed; additions require --add.
No fetch, build dependency, or automatic consumer discovery.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
REPOSITORY = "https://github.com/myrqyry/obs-plugin"
RUNTIME = Path("src/runtime")
MANIFEST = RUNTIME / "origin.json"
HEADER = re.compile(r"[a-z][a-z0-9-]*\.(?:h|hpp|cuh)")
COMMIT = re.compile(r"[0-9a-f]{40}")
DIGEST = re.compile(r"[0-9a-f]{64}")


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args],
                                   stderr=subprocess.PIPE)


def repo(path):
    root = path.resolve(strict=True)
    if Path(git(root, "rev-parse", "--show-toplevel").decode().strip()) != root:
        raise ValueError(f"Not a repository root: {root}")
    return root


def validate(pattern, value):
    if not isinstance(value, str) or not pattern.fullmatch(value):
        raise ValueError(f"Invalid pin field: {value!r}")
    return value


def digest(data):
    return hashlib.sha256(data).hexdigest()


def regular(root, path):
    current = root
    for part in path.parts:
        current /= part
        if current.is_symlink():
            raise ValueError(f"Unexpected symbolic link: {current}")
    if not current.is_file():
        raise ValueError(f"Not a regular file: {current}")
    return current


def unique_object(pairs):
    result = {}
    for name, value in pairs:
        if name in result:
            raise ValueError(f"Duplicate manifest key: {name}")
        result[name] = value
    return result


def source_bytes(source, revision, name):
    validate(COMMIT, revision)
    validate(HEADER, name)
    if git(source, "rev-parse", "--verify", revision + "^{commit}").decode().strip() != revision:
        raise ValueError("Revision must be an exact commit")
    path = (RUNTIME / name).as_posix()
    entry = git(source, "ls-tree", revision, "--", path)
    if not entry.startswith((b"100644 blob ", b"100755 blob ")):
        raise ValueError(f"No regular committed header: {revision}:{path}")
    return git(source, "show", revision + ":" + path)


def load(consumer, required):
    path = consumer / MANIFEST
    if not path.exists() and not path.is_symlink():
        if required:
            raise ValueError(f"Missing manifest: {path}")
        return {"schema": 1, "repository": REPOSITORY, "headers": {}}
    data = json.loads(regular(consumer, MANIFEST).read_text(encoding="utf-8"),
                      object_pairs_hook=unique_object)
    if (not isinstance(data, dict) or set(data) != {"schema", "repository", "headers"}
            or type(data["schema"]) is not int or data["schema"] != 1
            or data["repository"] != REPOSITORY
            or not isinstance(data["headers"], dict) or not data["headers"]):
        raise ValueError("Invalid runtime origin manifest")
    for name, pin in data["headers"].items():
        validate(HEADER, name)
        if not isinstance(pin, dict) or set(pin) != {"commit", "sha256"}:
            raise ValueError(f"Invalid pin: {name}")
        validate(COMMIT, pin["commit"])
        validate(DIGEST, pin["sha256"])
    return data


def check(consumer, source, data):
    for name, pin in sorted(data["headers"].items()):
        path = regular(consumer, RUNTIME / name)
        if digest(path.read_bytes()) != pin["sha256"]:
            raise ValueError(f"Consumer drift: {name}")
        if digest(source_bytes(source, pin["commit"], name)) != pin["sha256"]:
            raise ValueError(f"Source pin mismatch: {name}")
    print(f"{consumer.name}: verified {len(data['headers'])} runtime pins")


def replace_file(path, data, *, create=False):
    # Stage on the same filesystem so an interrupted write cannot truncate
    # an existing header. A multi-header update is still a Git checkpoint,
    # not a cross-file filesystem transaction.
    mode = path.stat().st_mode & 0o777 if path.exists() else 0o644
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as out:
            temporary = Path(out.name)
            out.write(data)
        temporary.chmod(mode)
        if create:
            os.link(temporary, path)  # Atomic publication without overwriting an existing file.
        else:
            os.replace(temporary, path)
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()


def pin(args, consumer, source, data):
    names = [validate(HEADER, name) for name in args.header]
    if len(set(names)) != len(names):
        raise ValueError("Duplicate header selection")
    baseline = {}
    for entry in args.baseline:
        name, sep, sha = entry.partition("=")
        if not sep or name not in names or name in baseline:
            raise ValueError("Baseline must refer to one selected header")
        baseline[name] = validate(DIGEST, sha)

    # Validate the entire existing receipt and all selected files before writes.
    paths = [str(MANIFEST), *(str(RUNTIME / name) for name in names)]
    if git(consumer, "status", "--porcelain", "--untracked-files=all", "--", *paths):
        raise ValueError("Selected consumer paths have uncommitted changes")
    check(consumer, source, data)
    src = consumer / "src"
    runtime = consumer / RUNTIME
    if not src.is_dir() or src.is_symlink() or runtime.is_symlink() or (runtime.exists() and not runtime.is_dir()):
        raise ValueError("Consumer must have a regular src directory and runtime path")
    pending = {}
    for name in names:
        rel = RUNTIME / name
        path = consumer / rel
        new = source_bytes(source, args.revision, name)
        if not path.exists() and not path.is_symlink():
            if not args.add or name in baseline or name in data["headers"]:
                raise ValueError(f"Missing consumer header; explicit --add required: {name}")
            pending[name] = (path, None, new)
            continue
        git(consumer, "ls-files", "--error-unmatch", "--", str(rel))
        path = regular(consumer, rel)
        old = path.read_bytes()
        if name in baseline:
            if name in data["headers"] or digest(old) != baseline[name]:
                raise ValueError(f"Reviewed baseline does not match an unpinned header: {name}")
        elif name not in data["headers"] and old != new:
            raise ValueError(f"Unpinned header differs; review and supply its exact baseline: {name}")
        pending[name] = (path, old, new)
    runtime.mkdir(exist_ok=True)
    for name, (path, old, new) in pending.items():
        if old is None:
            replace_file(path, new, create=True)
        elif path.read_bytes() != old:
            raise ValueError(f"Consumer changed during preflight: {name}")
        elif old != new:
            replace_file(path, new)
        data["headers"][name] = {"commit": args.revision, "sha256": digest(new)}
    replace_file(consumer / MANIFEST,
                 (json.dumps(data, indent=2, sort_keys=True) + "\n").encode("utf-8"))
    check(consumer, source, data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("pin", "check"))
    parser.add_argument("--consumer", required=True, type=Path)
    parser.add_argument("--source", default=ROOT, type=Path)
    parser.add_argument("--revision")
    parser.add_argument("--header", action="append", default=[])
    parser.add_argument("--baseline", action="append", default=[])
    parser.add_argument("--add", action="store_true", help="Explicitly allow missing selected headers to be added")
    args = parser.parse_args()
    try:
        source, consumer = repo(args.source), repo(args.consumer)
        origin = git(source, "config", "--get", "remote.origin.url").decode().strip()
        if origin not in {REPOSITORY, REPOSITORY + ".git",
                          "git@github.com:myrqyry/obs-plugin.git",
                          "ssh://git@github.com/myrqyry/obs-plugin.git"}:
            raise ValueError("Source origin is not the canonical OBS starter")
        if source == consumer:
            raise ValueError("Source and consumer must be distinct repositories")
        data = load(consumer, required=args.action == "check")
        if args.action == "check":
            if args.revision or args.header or args.baseline or args.add:
                raise ValueError("Check takes no revision, header, baseline, or add")
            check(consumer, source, data)
        else:
            validate(COMMIT, args.revision)
            if not args.header:
                raise ValueError("Select at least one header")
            pin(args, consumer, source, data)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"runtime-pins: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
