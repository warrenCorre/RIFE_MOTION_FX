"""Checks our RIFE engine, alone and through the built plugin and its worker process, against the installed
rife-ncnn-vulkan on moving test frames. Needs Python, numpy, FFmpeg and a Release build. Resolve is not involved.

python tools/compare_rife.py <folder with rife-ncnn-vulkan.exe and rife-v4.6>

Passes when every frame agrees to at least 55 dB and the plugin gives the same bytes as the engine. Measured 2027-01-02: 60 to 66 dB; the CLI repeats itself exactly.
"""
import os
import subprocess
import sys
from pathlib import Path

import numpy as np

LIMIT_DB = 55
STEPS = ("0.25", "0.5", "0.75")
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


def main():
    cli = Path(sys.argv[1])
    release = root / "build/Release"
    data = work / "data"
    data.mkdir(parents=True, exist_ok=True)
    (data / "model_folder.txt").write_text(str(cli / "rife-v4.6"), encoding="utf-8")
    worst, same = np.inf, True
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
                        work / f"{name}_ours.bgr", *STEPS], check=True, capture_output=True)
        plugin = subprocess.run([release / "mini_host.exe", release / "RIFEMotionFX.ofx.bundle/Contents/Win64/RIFEMotionFX.ofx",
                                 str(w), str(h), work / f"{name}.bgr", work / f"{name}_plugin.bgr", *STEPS],
                                env={**os.environ, "RMFX_DATA_DIR": str(data)}, capture_output=True, text=True)
        times = [line.split("=")[-1] for line in plugin.stdout.splitlines() if line.startswith("position=")]
        equal = plugin.returncode == 0 and (work / f"{name}_ours.bgr").read_bytes() == (work / f"{name}_plugin.bgr").read_bytes()
        same &= equal
        print(f"{name} plugin and engine {'agree exactly' if equal else 'DIFFER'}; ms per frame, first with model load:", *times)
        if not equal:
            print(plugin.stdout)
        ours = np.fromfile(work / f"{name}_ours.bgr", np.uint8).reshape(6, -1).astype(int)
        for i, number in enumerate((2, 3, 4, 6, 7, 8)):
            reference = np.frombuffer(ffmpeg("-i", output / f"{number:08}.png", *raw, "-"), np.uint8).astype(int)
            error = np.abs(ours[i] - reference)
            db = 10 * np.log10(65025 / max((error**2).mean(), 1e-9))
            worst = min(worst, db)
            print(f"{name} pair {i // 3 + 1} timestep {STEPS[i % 3]}: {db:.2f} dB, largest difference {error.max()}")
    passed = bool(worst >= LIMIT_DB and same)
    print(f"worst {worst:.2f} dB, limit {LIMIT_DB} dB:", "PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
