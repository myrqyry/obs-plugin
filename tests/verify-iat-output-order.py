"""Qualify named output selection using temporary variants of a trusted local IAT graph.

Usage: python verify-iat-output-order.py TEST_EXE ORT_LIBRARY PIDINET IAT REFERENCE
Requires onnx, existing CPU-compatible runtime/library loader path, and local
models. The original model is never modified. No downloads.
"""
import copy
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import onnx

exe, runtime, pidinet, iat, reference = (Path(p).resolve(strict=True) for p in sys.argv[1:])
original = onnx.load(str(iat))
assert [o.name for o in original.graph.output] == ["mul", "add", "enhanced"]
env = {k: v for k, v in os.environ.items() if not k.startswith("STARTER_TEST_")}
env["STARTER_TEST_IAT_REFERENCE"] = str(reference)


def check(graph, path, expected_error=None):
    onnx.checker.check_model(graph)
    onnx.save(graph, str(path))
    env["STARTER_TEST_IAT_MODEL"] = str(path)
    result = subprocess.run(
        [str(exe), str(runtime), str(pidinet), "cpu"],
        env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        timeout=60, check=False,
    )
    if expected_error is None:
        if result.returncode or "IAT profile: PASS" not in result.stdout:
            raise RuntimeError(result.stdout)
    elif result.returncode == 0 or expected_error not in result.stdout:
        raise RuntimeError(result.stdout)
    print(path.stem, "PASS", flush=True)


with tempfile.TemporaryDirectory(prefix="iat-output-contract-") as directory:
    root = Path(directory)
    # Same actual graph and tensors; only output enumeration changes.
    for order in [(2, 0, 1), (1, 2, 0)]:
        graph = copy.deepcopy(original)
        outputs = [copy.deepcopy(graph.graph.output[i]) for i in order]
        del graph.graph.output[:]
        graph.graph.output.extend(outputs)
        check(graph, root / ("reordered-" + "".join(map(str, order)) + ".onnx"))
    graph = copy.deepcopy(original)
    del graph.graph.output[0]
    check(graph, root / "missing-auxiliary.onnx", "Unexpected model input/output count")
    graph = copy.deepcopy(original)
    # Keep three equal-shaped outputs but replace the advertised add
    # map with a different, valid name. Shape/count alone must not pass.
    graph.graph.node.append(onnx.helper.make_node("Identity", ["add"], ["unexpected"]))
    graph.graph.output[1].name = "unexpected"
    check(graph, root / "unknown-auxiliary.onnx", "Invalid or duplicate IAT output")
