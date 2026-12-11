#!/usr/bin/env python3
"""Capture real OBS source/filter cases, stills, and optional animated WebP."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def run(*args, **kwargs):
    return subprocess.run([str(a) for a in args], check=True, timeout=120, **kwargs)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("runner", type=Path)
    p.add_argument("module", type=Path)
    p.add_argument("data", type=Path)
    p.add_argument("input", type=Path, help="Public or synthetic source clip")
    p.add_argument("cases", type=Path, help="JSON list: slug, label, kind, id, settings")
    p.add_argument("output", type=Path)
    p.add_argument("--display", action="store_true", help="Use current GPU display (no desktop screenshots)")
    p.add_argument("--animated", action="store_true")
    p.add_argument("--seconds", type=int, choices=range(1, 9), default=3)
    p.add_argument("--width", type=int, choices=(320, 640, 1280), default=640)
    a = p.parse_args()
    from PIL import Image, ImageDraw
    runner, module, data, source, cases_path, output = (v.expanduser().resolve() for v in
        (a.runner, a.module, a.data, a.input, a.cases, a.output))
    for f in (runner, module, source, cases_path):
        if not f.is_file(): p.error(f"missing file: {f}")
    if not data.is_dir() or output.exists() or output.is_symlink(): p.error("missing data or existing output")
    cases = json.loads(cases_path.read_text())
    if not isinstance(cases, list) or not 1 <= len(cases) <= 64: p.error("1–64 cases required")
    seen = set()
    for case in cases:
        if not isinstance(case, dict): p.error("each case must be an object")
        slug = case.get("slug", "")
        if (not isinstance(slug, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,63}", slug)
                or slug in seen or case.get("kind") not in ("baseline", "filter", "source")
                or not isinstance(case.get("label"), str) or not isinstance(case.get("id"), str)
                or not isinstance(case.get("settings"), dict)):
            p.error("invalid or duplicate case")
        seen.add(slug)
    fps = 30
    w, h = a.width, a.width * 9 // 16
    size = w * h * 4
    if size * fps * a.seconds > 256 * 1024**2: p.error("clip exceeds capture memory budget")
    output.mkdir()
    (output / "logs").mkdir()
    (output / "screenshots").mkdir()
    receipt = {"module_sha256": digest(module), "input_sha256": digest(source),
               "cases_sha256": digest(cases_path), "renderer": "current-display" if a.display else "Mesa/Xvfb",
               "size": [w,h], "fps": fps, "cases": []}
    with tempfile.TemporaryDirectory(prefix="obs-showcase-", dir=output) as temporary:
        work = Path(temporary)
        raw = work / "input.rgba"
        run("ffmpeg", "-nostdin", "-v", "error", "-i", source,
            "-vf", f"fps={fps},scale={w}:{h}:force_original_aspect_ratio=decrease,pad={w}:{h}:(ow-iw)/2:(oh-ih)/2,format=rgba",
            "-frames:v", fps*a.seconds, "-pix_fmt", "rgba", "-f", "rawvideo", raw)
        count, rem = divmod(raw.stat().st_size, size)
        if rem or count < 2: raise ValueError("Incomplete input clip")
        for case in cases:
            slug = case["slug"]
            home = work / slug
            home.mkdir()
            settings = home / "settings.json"
            settings.write_text(json.dumps(case["settings"]))
            rendered = home / "capture.bgra"
            env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home/"config"),
                       XDG_DATA_HOME=str(home/"data"), XDG_CACHE_HOME=str(home/"cache"))
            if not a.display: env["LIBGL_ALWAYS_SOFTWARE"] = "1"
            launch = [] if a.display else ["xvfb-run", "-a"]
            with (output/"logs"/(slug+".log")).open("w") as log:
                run(*launch, runner, module, data, raw, w, h, fps, 1, case["kind"],
                    case["id"], settings, rendered, env=env, stdout=log, stderr=subprocess.STDOUT)
            if rendered.stat().st_size != count*size: raise ValueError(f"incomplete capture: {slug}")
            args = ["-f","rawvideo","-pixel_format","bgra","-video_size",f"{w}x{h}","-framerate",fps,"-i",rendered]
            png = output/"screenshots"/(slug+".png")
            run("ffmpeg","-nostdin","-v","error",*args,"-ss",str(count//3/fps),"-frames:v",1,png)
            with Image.open(png) as im:
                im.verify()
            if a.animated:
                run("ffmpeg","-nostdin","-v","error",*args,"-vf","fps=15","-c:v","libwebp_anim",
                    "-quality",80,"-loop",0,"-an",output/(slug+".webp"))
            record = {**case,"png":str(png.relative_to(output)),"sha256":digest(png),"frames":count}
            if a.animated:
                animation = output/(slug+".webp")
                with Image.open(animation) as im:
                    record.update(webp=animation.name, webp_frames=im.n_frames, webp_sha256=digest(animation))
            receipt["cases"].append(record)
            (output/"manifest.json").write_text(json.dumps(receipt,indent=2)+"\n")
            rendered.unlink()
    # Contact sheet is derived only from the actual captures.
    cols = min(3,len(cases))
    tw,th = 480,270
    sheet = Image.new("RGB",(cols*tw,((len(cases)+cols-1)//cols)*(th+28)),(24,24,24))
    draw = ImageDraw.Draw(sheet)
    for i, case in enumerate(receipt["cases"]):
        x,y=(i%cols)*tw,(i//cols)*(th+28)
        with Image.open(output/case["png"]) as im:
            sheet.paste(im.convert("RGB").resize((tw,th)),(x,y+28))
        draw.text((x+12,y+7),case["label"],fill="white")
    sheet.save(output/"contact-sheet.png")
    print(f"Captured {len(cases)} actual OBS cases to {output}")


if __name__ == "__main__":
    main()
