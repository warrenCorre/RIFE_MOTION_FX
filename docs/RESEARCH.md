# Research and benchmarks

Date: 2027-01-01, for the DaVinci Resolve version; the parts about Resolve and OpenFX were removed on 2027-01-02 and are in the tag `resolve-0.6`. Research on
After Effects is in [AFTER_EFFECTS.md](AFTER_EFFECTS.md). Evidence labels used in every document:

- **[Measured]** run or read on the target machine
- **[Official]** Adobe or upstream project documentation or source
- **[Reported]** another project's claim or test, not reproduced here
- **[Unverified]** a hypothesis that must be tested

## 1. Target machine [Measured]

| Item | Value |
|---|---|
| OS | Windows 11 Pro, build 26300, x64 |
| CPU | Ryzen 7 5825U, 8 cores / 16 threads |
| RAM | 16 GB installed (one DIMM, DDR4-3200), 15.4 GB usable, 5.6 GB free when inspected |
| Disk | 118.8 GB free on C: |
| GPU | AMD Radeon integrated (device 15E7), driver 26.5.2 |
| GPU memory | 512 MB reserved; the largest Vulkan heap is 7.45 GiB of shared system RAM |
| Vulkan | device API 1.3.260, loader 1.3.300 |
| Vulkan features | FP16 and INT8 arithmetic, 16-bit and 8-bit storage, subgroup size 64 |
| Vulkan limit | 2 GiB maximum single allocation; compute queue family with 2 queues |

Having one DIMM means single-channel memory. An integrated GPU depends on memory bandwidth, so a
second matching module would probably help inference. This has not been measured.

### Development tools [Measured]

| Tool | State |
|---|---|
| Git 2.55, VS Code, Node, Python 3.12 and 3.14 | installed |
| FFmpeg / FFprobe 9.0.2 (GPL build) | installed, on PATH |
| rife-ncnn-vulkan CLI with 11 models | installed |
| Flowframes 1.36, After Effects 2026 | installed |
| Visual Studio Build Tools 2022 17.14.47: MSVC 19.44, Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1 | installed 2027-01-01, after Phase 0; not on PATH |
| Vulkan SDK | **missing** (the runtime is present) |

## 2. Existing implementations

### carrapido/AnimeFlow (MIT, macOS, Metal)

Not usable here (Metal only), but it solves the anime half of the problem. Tested in the Fusion page of
Resolve Studio 20.3.1. [Reported]

- Finds the first frame of the current drawing and of the next one, then interpolates across the whole
  hold. Limits: longest repeat, repeat tolerance, and a "hold above" cut threshold.
- Compares block-averaged luma, which ignores grain.
- Provides Speed % and a keyframeable source Frame number.

### rife-ncnn-vulkan (MIT), last release 2022-10-29

- v4 models accept an arbitrary timestep. Older models do not: the CLI refuses with "only rife-v4 model
  support custom numframe and timestep". [Measured]
- Input and output are 8-bit RGB. The engine pads to multiples of 32. [Official: source]
- `load_param_model` does not stop when a model file is missing and goes on to use a null file handle,
  which would crash the calling process. Validate paths first. [Official: source]
- Its pinned ncnn needs the Vulkan SDK. Current ncnn has `NCNN_SIMPLEVK` on by default, which removes that need: the RIFE code
  builds against ncnn `20261020` without the SDK, with one line switched off (`use_shader_pack8`, gone from ncnn). [Measured]
- Built that way, it matches the installed CLI to 60 to 66 dB with rife-v4.6, and both score the same against a known true frame
  (33.7 and 35.7 dB). The CLI repeats itself exactly. Speed is the same: 665 and 654 ms per 1080p frame, on battery. [Measured]
- It takes and returns 8-bit pictures only, and it ignores GPU errors during inference. [Official: source]
- Checked 2027-01-02: [Official: source] the last commit is `a7532fc` (2022-10-23). Its CMake file calls
  `find_package(Vulkan REQUIRED)`, so we need our own build file to avoid the SDK. Shaders are embedded as text and compiled when
  the program runs. WebP is used only for image files, which our worker does not need.
- ncnn release `20261020`: Vulkan is off by default and must be switched on; the in-house Vulkan loader is on by default; glslang is
  built from source and comes with the full source archive (24.7 MB). [Official: source]

## 3. The user's quality baseline [Measured]

- `RIFE.cmd` runs the CLI with **rife-v4.6** and a 2x, 4x or 8x multiplier.
- Flowframes was also used on 2026-12-30, and its installed ncnn model is **rife-v3.1**.
- The brief says the praised results came from the CLI, so v4.6 is the working baseline. **The user still
  needs to confirm this.**

CLI behaviour to remember when comparing: with `-n N*multiplier`, the tail frames clamp to the last source
frame, so the end of every clip contains repeats.

## 4. Benchmarks on the target GPU [Measured]

Synthetic `testsrc2` frames, 9 inputs, `-j 1:1:1`, no editing program open. Cost per interpolated frame is the
difference between the 4x run (24 interpolations) and the 2x run (8), so start-up is excluded. PNG
reading and writing is included.

| rife-v4.6 | GPU (Vulkan) | CPU (8 threads) |
|---|---|---|
| 960x540 | 0.16 s | about 0.56 s |
| 1280x720 | 0.30 s | not run |
| 1920x1080 | **0.56 s** | over 1 s; stopped at the 14 s cap with 11 of 18 files written |

| Model, 1080p, 2x run of 9 frames | Total time |
|---|---|
| rife-v4.6 | 6.1 s |
| rife-v3.1 | 17.6 s |
| rife-anime (v1.8) | 17.5 s |

- Peak memory at 1080p on GPU: 649 MB process RAM, 362 MB shared and 108 MB dedicated GPU memory.
- Peak RAM at 1080p on CPU: at least 1.7 GB (run was capped).
- A single pair including start-up: 1.7 s at 1080p.
- GPU and CPU results for one 540p pair agree at 42.8 dB PSNR: close, not identical.
- The midpoint was inspected by eye: moving elements sit halfway, with no corruption.

Limits of these numbers: synthetic content, one run each, nothing else competing for the GPU. Anime quality
was **not** evaluated, because no user footage was opened.

Example: 2 s of 24 fps footage at 25% speed needs about 144 generated frames, or roughly 80 s at 1080p.

## 5. Models

| Model | Arbitrary timestep | Notes |
|---|---|---|
| rife-v4.6 | yes | installed, baseline, fastest tested |
| rife-v4 | yes | installed, older than 4.6 |
| rife-v3.1 and earlier | no | midpoint only, about 3x slower here |
| rife-anime | no | based on RIFE 1.8; the name does not make it the best anime choice |
| v4.18, 4.22-lite, 4.25, 4.26 | yes | not installed; later candidates |

Practical-RIFE publishes LPIPS on ATD, an animation dataset (lower is better): 4.18 = 0.0387,
4.22-lite = 0.0401, 4.26 = 0.0411, 4.25 = 0.0415, 4.3 = 0.0463. v4.6 is not in the table. [Official]
4.18 is therefore the first candidate for an anime comparison, judged on the user's own clips.

## 6. Licences

| Component | Licence | Effect |
|---|---|---|
| rife-ncnn-vulkan | MIT | may be reused with the notice |
| ncnn | BSD-3-Clause plus bundled third-party terms | keep the notices |
| Practical-RIFE models | README: model downloads use the project's MIT licence | keep attribution; recheck any third-party ncnn conversion |
| AnimeFlow | MIT | ideas and code reusable with attribution |
| Installed FFmpeg | GPL build | development tool only; do not link or bundle |

Private use raises no obstacle. Recheck everything before any distribution.

## 7. Sources

- https://github.com/carrapido/AnimeFlow
- https://github.com/nihui/rife-ncnn-vulkan
- https://github.com/hzwer/Practical-RIFE
- https://github.com/styler00dollar/VapourSynth-RIFE-ncnn-Vulkan
- https://github.com/Tencent/ncnn
