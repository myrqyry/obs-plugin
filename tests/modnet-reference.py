"""Explicit local CPU oracle for the MODNet RGB / [-1,1] profile.
Requires numpy and onnxruntime. No downloads or model discovery.
Usage: python modnet-reference.py /absolute/model.onnx /path/reference.rgba
"""
import sys
from pathlib import Path
import numpy as np
import onnxruntime as ort

model, output = map(Path, sys.argv[1:])
if not model.is_absolute() or not model.is_file():
    raise SystemExit("Expected a local absolute model path")
opts = ort.SessionOptions()
opts.intra_op_num_threads = 2
session = ort.InferenceSession(str(model), sess_options=opts, providers=["CPUExecutionProvider"])
y, x = np.indices((256, 256))
rgb = np.stack([(x * 3 + y) % 256, (y * 5 + x) % 256, (x + y * 7) % 256], axis=-1).astype(np.uint8)
alpha = ((x + y * 3) % 256).astype(np.uint8)
tensor = rgb.astype(np.float32).transpose(2, 0, 1)[None] * np.float32(2 / 255) - np.float32(1)
mask, = session.run(["output"], {"input": tensor})
assert mask.shape == (1, 1, 256, 256) and np.isfinite(mask).all()
gray = np.floor(np.clip(mask[0, 0], 0, 1) * alpha + np.float32(.5)).astype(np.uint8)
rgba = np.stack([gray, gray, gray, alpha], axis=-1)
output.write_bytes(rgba.tobytes())
print("MODNet independent CPU oracle:", mask.shape, "range", float(mask.min()), float(mask.max()))
