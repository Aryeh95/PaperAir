#!/usr/bin/env python3
"""
Optical 4.26" EE05 e-paper simulator for PaperAir.

Compiles PaperAir's real 800x480 UI (lib/ui/src/screen.cpp) with M5GFX's offscreen
sprite engine (no SDL2 required), quantizes through epd_ee05's 9-tone calibrated LUT,
and blends the 4-level panel dots using the measured reflectances & dot-gain model
from weathergov-epd/tools/sim480 (measured_426.json).

Usage:
    python preview/ee05_sim/sim_ee05.py
"""

import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT_DIR = os.path.join(ROOT, "preview", "ee05")   # the PaperDIY's own previews stay in preview/


def find_m5gfx():
    for env in ("ee05", "paperdiy", "preview"):
        cand = os.path.join(ROOT, ".pio", "libdeps", env, "M5GFX", "src")
        if os.path.isdir(cand):
            return cand
    raise SystemExit("M5GFX not found in .pio/libdeps; run `pio run -e ee05` first.")


def find_cxx():
    for cand in (shutil.which("g++"), shutil.which("clang++"), r"C:\msys64\ucrt64\bin\g++.exe"):
        if cand and os.path.isfile(cand):
            return cand
    raise SystemExit("No C++17 compiler (g++/clang++) found in PATH.")


def windows2x2(a):
    pad = [(0, 1), (0, 1)] + [(0, 0)] * (a.ndim - 2)
    p = np.pad(a, pad, mode="edge")
    return np.stack([p[:-1, :-1], p[:-1, 1:], p[1:, :-1], p[1:, 1:]])


def blend_greys(idx, json_path):
    """Optical 2x2 dot-gain & reflectance blend (supports 4- or 5-level measured JSON)."""
    m = json.load(open(json_path))
    lvl = np.array([m["level"][str(k)] for k in range(len(m["level"]))], dtype=np.float64)
    view = windows2x2(lvl[idx]).mean(axis=0)
    q = windows2x2(idx)
    lo, hi = q.min(axis=0), q.max(axis=0)
    one = lo == hi
    view[one] = lvl[lo[one]]
    two = ~one & ((q == lo) | (q == hi)).all(axis=0)
    for key, col in m["mix"].items():
        a, b = (int(x) for x in key.split("+"))
        sel = two & (lo == a) & (hi == b)
        if not sel.any():
            continue
        share = (q == a).sum(axis=0)[sel] / 4.0
        mid = np.array(col, dtype=np.float64)
        xs = [0.0, 0.5, 1.0]
        view[sel] = np.stack(
            [np.interp(share, xs, [lvl[b, ch], mid[ch], lvl[a, ch]]) for ch in range(3)],
            axis=-1,
        )
    return view


def main():
    m5 = find_m5gfx()
    cxx = find_cxx()
    env = os.environ.copy()
    cxx_dir = os.path.dirname(cxx)
    if cxx_dir:
        env["PATH"] = cxx_dir + os.pathsep + env.get("PATH", "")

    srcs = [
        os.path.join(HERE, "sim_ee05.cpp"),
        os.path.join(HERE, "lgfx_stubs.cpp"),
        os.path.join(ROOT, "lib", "ui", "src", "screen.cpp"),
        os.path.join(m5, "lgfx", "v1", "LGFXBase.cpp"),
        os.path.join(m5, "lgfx", "v1", "lgfx_fonts.cpp"),
        os.path.join(m5, "lgfx", "v1", "lgfx_v1.cpp"),
    ]
    srcs += sorted(glob.glob(os.path.join(m5, "lgfx", "Fonts", "*", "*.c")))
    srcs += sorted(glob.glob(os.path.join(m5, "lgfx", "utility", "*.c")))

    os.makedirs(OUT_DIR, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="paperair_ee05_sim_") as tmp:
        exe = os.path.join(tmp, "sim_ee05.exe" if os.name == "nt" else "sim_ee05")
        cmd = [
            cxx, "-std=c++17", "-O2",
            "-ffunction-sections", "-fdata-sections",
            "-DBOARD_XIAO_EE05", "-DLGFX_SDL",
            f"-I{os.path.join(HERE, 'sdl_stub')}",
            f"-I{m5}",
            f"-I{os.path.join(ROOT, 'lib', 'air', 'src')}",
            f"-I{os.path.join(ROOT, 'lib', 'ui', 'src')}",
            *srcs,
            "-Wl,--gc-sections",
            "-o", exe,
        ]
        print("Compiling EE05 simulator...")
        subprocess.check_call(cmd, env=env)
        subprocess.check_call([exe, tmp], env=env)

        meas = os.path.join(HERE, "measured_426_custom.json")
        check = "--check" in sys.argv
        expected = {os.path.basename(p) for p in glob.glob(os.path.join(OUT_DIR, "*.png"))}
        for fn in sorted(os.listdir(tmp)):
            if not fn.endswith(".idx"):
                continue
            idx = np.fromfile(os.path.join(tmp, fn), dtype=np.uint8).reshape(480, 800)
            view = blend_greys(idx, meas)
            view = np.where(view <= 0.0031308, 12.92 * view, 1.055 * np.clip(view, 0, 1) ** (1 / 2.4) - 0.055)
            out_png = os.path.join(OUT_DIR, fn[:-4] + ".png")
            pixels = np.clip(view * 255 + 0.5, 0, 255).astype(np.uint8)
            if check:
                expected.discard(os.path.basename(out_png))
                baseline = np.asarray(Image.open(out_png).convert("RGB"), dtype=np.int16)
                # Tolerate small differences in libm rounding across host platforms.
                if baseline.shape != pixels.shape or np.mean(np.abs(baseline - pixels) > 20) > 0.001:
                    raise SystemExit("Screen changed: " + fn)
            else:
                Image.fromarray(pixels).save(out_png)
            print("Rendered:", out_png)
        if check and expected:
            raise SystemExit("Missing scenarios: " + str(expected))


if __name__ == "__main__":
    main()
