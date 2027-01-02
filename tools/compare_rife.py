"""Slows a short synthetic clip to 25% with the built plugin, in the mini host, and compares every frame with the installed
rife-ncnn-vulkan. Needs Python, numpy, FFmpeg and a Release build. Resolve is not involved.

python tools/compare_rife.py <folder with rife-ncnn-vulkan.exe and rife-v4.6>

Passes when every frame agrees to at least 55 dB and the plugin passes on the exact bytes of originals and engine. Measured 2027-01-02: 60 to 66 dB; the CLI repeats itself exactly.
"""
import os
import subprocess
import sys
from pathlib import Path

import numpy as np

LIMIT_DB = 55
STEPS = ("0.25", "0.5", "0.75")
KINDS = ["original", "generated", "generated", "generated", "same"]
root = Path(__file__).resolve().parent.parent
work = root / "build" / "compare"


def texture(rng, w, h):
    total = np.zeros((h, w, 3))
    for cell, gain in ((240, 0.5), (60, 0.3), (12, 0.2)):
        grid = rng.random((h // cell + 2, w // cell + 2, 3))
        y, x = np.arange(h) / cell, np.arange(w) / cell
        yi, xi = y.astype(int), x.astype(int)
        fy, fx = (y - yi)[:, None, None], (x - xi)[None, :, None]
        top = grid[yi][:, xi] * (1 - fx) + grid[yi][:, xi + 1] * fx
        bottom = grid[yi + 1][:, xi] * (1 - fx) + grid[yi + 1][:, xi + 1] * fx
        total += (top * (1 - fy) + bottom * fy) * gain
    return total


def make_frames(w, h, pan, move):
    """Three frames: a panning background with thin lines, and a disc that moves faster."""
    rng = np.random.default_rng(7)
    back, disc = texture(rng, w + 2 * pan, h), texture(rng, w, h) * 0.6 + 0.4 * np.array([0.1, 0.5, 1.0])
    back[:, ::97] = 0.95
    y, x = np.mgrid[0:h, 0:w]
    frames = []
    for i in range(3):
        frame = back[:, i * pan : i * pan + w].copy()
        inside = (x - w * 0.35 - i * move) ** 2 + (y - h * 0.5 - i * move * 0.3) ** 2 < (h * 0.2) ** 2
        frame[inside] = np.roll(disc, i * move, 1)[inside]
        frames.append((frame.clip(0, 1) * 255 + 0.5).astype(np.uint8))
    return np.stack(frames)


def ffmpeg(*args, data=None):
    return subprocess.run(["ffmpeg", "-v", "error", "-y", *map(str, args)], input=data, stdout=subprocess.PIPE, check=True).stdout


def decibels(ours, reference):
    error = np.abs(ours.astype(int) - reference)
    return 10 * np.log10(65025 / max((error**2).mean(), 1e-9)), error.max()


def main():
    cli = Path(sys.argv[1])
    release = root / "build/Release"
    data = work / "data"
    data.mkdir(parents=True, exist_ok=True)
    (data / "model_folder.txt").write_text(str(cli / "rife-v4.6"), encoding="utf-8")
    passed, worst = True, np.inf
    for w, h, pan, move in ((1920, 1080, 12, 40), (1000, 562, 5, 18)):
        name = f"{w}x{h}"
        source, output = work / f"{name}_in", work / f"{name}_cli"
        source.mkdir(parents=True, exist_ok=True)
        output.mkdir(exist_ok=True)
        frames = make_frames(w, h, pan, move)
        frames.tofile(work / f"{name}.bgr")
        raw = ("-f", "rawvideo", "-pix_fmt", "bgr24")
        ffmpeg(*raw, "-s", name, "-i", "-", source / "%d.png", data=frames.tobytes())
        # 12 output frames from 3 inputs: each source frame, then timesteps 0.25, 0.5 and 0.75 after it.
        subprocess.run([cli / "rife-ncnn-vulkan.exe", "-m", cli / "rife-v4.6", "-i", source, "-o", output, "-n", "12",
                        "-j", "1:1:1"], check=True, capture_output=True)
        subprocess.run([release / "rife_frames.exe", cli / "rife-v4.6", str(w), str(h), work / f"{name}.bgr",
                        work / f"{name}_engine.bgr", *STEPS], check=True, capture_output=True)
        plugin = subprocess.run([release / "mini_host.exe", release / "RIFEMotionFX.ofx.bundle/Contents/Win64/RIFEMotionFX.ofx",
                                 str(w), str(h), work / f"{name}.bgr", work / f"{name}_plugin.bgr", "25"],
                                env={**os.environ, "RMFX_DATA_DIR": str(data)}, capture_output=True, text=True)
        shown = [line.split() for line in plugin.stdout.splitlines() if line.split()[0] in KINDS]
        if plugin.returncode or [line[0] for line in shown] != KINDS[:4] * 2 + KINDS[:1] + ["same"] * 3:
            print(f"{name} FAILED\n{plugin.stdout}")
            return 1
        ours = np.fromfile(work / f"{name}_plugin.bgr", np.uint8).reshape(12, -1)
        engine = np.fromfile(work / f"{name}_engine.bgr", np.uint8).reshape(6, -1)
        exact = all((ours[i * 4] == frames[i].ravel()).all() for i in range(3))
        exact &= bool((ours[[1, 2, 3, 5, 6, 7]] == engine).all())
        passed &= exact
        print(f"{name}: originals and engine frames {'exact' if exact else 'DIFFER'}; ms:", *(line[1] for line in shown))
        for i in range(12):
            reference = np.frombuffer(ffmpeg("-i", output / f"{i + 1:08}.png", *raw, "-"), np.uint8)
            db, largest = decibels(ours[i], reference)
            worst = min(worst, db)
            print(f"{name} frame {i} at {i / 4:.2f}, {shown[i][0]}: {db:.2f} dB, largest difference {largest}")
    passed &= bool(worst >= LIMIT_DB)
    print(f"worst {worst:.2f} dB, limit {LIMIT_DB} dB:", "PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
