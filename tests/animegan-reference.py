"""Generate an independent CPU RGBA oracle from a trusted local AnimeGAN model.
Usage: python animegan-reference.py /absolute/model.onnx /path/reference.rgba
Requires NumPy and ONNX Runtime; never downloads a model.
"""
import sys
from pathlib import Path
import numpy as np
import onnxruntime as ort

model, output = map(Path, sys.argv[1:])
if not model.is_absolute() or not model.is_file():
    raise SystemExit("Expected an existing absolute model path")
opts = ort.SessionOptions()
opts.intra_op_num_threads = 2
session = ort.InferenceSession(str(model), sess_options=opts, providers=["CPUExecutionProvider"])
y, x = np.indices((256, 256))
rgb = np.stack([(x * 3 + y) % 256, (y * 5 + x) % 256, (x + y * 7) % 256], axis=-1).astype(np.uint8)
alpha = ((x + y * 3) % 256).astype(np.uint8)
# Explicit NHWC and the Sight normalization recipe.
tensor = (rgb.astype(np.float32) / np.float32(255)) * np.float32(2) - np.float32(1)
image, = session.run(["generator/G_MODEL/out_layer/Tanh:0"], {"generator_input:0": tensor[None]})
assert image.shape == (1, 256, 256, 3) and np.isfinite(image).all()
color = np.floor(np.clip((image[0] + np.float32(1)) * np.float32(.5), 0, 1) * alpha[..., None] + np.float32(.5)).astype(np.uint8)
rgba = np.concatenate([color, alpha[..., None]], axis=-1)
output.write_bytes(rgba.tobytes())
print("AnimeGAN independent CPU oracle:", image.shape, "range", float(image.min()), float(image.max()))
