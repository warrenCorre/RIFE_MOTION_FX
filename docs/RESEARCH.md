# Phase 0 research

Date: 2027-01-01. Evidence labels used in every document:

- **[Measured]** run or read on the target machine during Phase 0
- **[Official]** Blackmagic, OpenFX or upstream project documentation or source
- **[Reported]** another project's claim or test, not reproduced here
- **[Unverified]** a hypothesis that Phase 1 must test

Nothing has been built or loaded into Resolve yet.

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
| DaVinci Resolve 21.2.2 (registered as "DaVinci Resolve", not "Studio") | installed; log folders are empty, so it has probably never been launched |
| Blackmagic OpenFX developer kit | installed with Resolve |
| rife-ncnn-vulkan CLI with 11 models | installed |
| Flowframes 1.36, After Effects 2026 | installed |
| Visual Studio Build Tools 2022 17.14.47: MSVC 19.44, Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1 | installed 2027-01-01, after Phase 0; not on PATH |
| Vulkan SDK | **missing** (the runtime is present) |

## 2. Resolve 21 Free

### Third-party OFX plugins

- Blackmagic's feature table (September 2026, for 21.1) lists "Third party effects and plugins" as
  "Yes" on desktop. The same table writes "Studio" for Studio-only rows. [Official]
- `Gyom03/rife-ofx` states it was tested with Resolve Free. [Reported]
- "OpenFX DaVinci Resolve Renderer" is Studio-only, but it is a different product: it exposes Resolve
  grades inside Fusion Studio. It does not affect us. [Official]
- Install location: `C:\Program Files\Common Files\OFX\Plugins\<Name>.ofx.bundle`. [Official]
  The folder does not exist here yet, and creating it needs administrator rights. [Measured]

### Scripting is no longer a dependable route

- Blackmagic's 21.1 notes: Python scripting moved to Studio, and "Advanced scripting now requires
  DaVinci Resolve Studio". The feature table lists "Scripting API" and workflow integration as Studio.
  [Official]
- Sources disagree on whether anything remains in the Free console. [Reported]
- Resolve 21.1 has a built-in MCP server (File > Setup AI Assistants). Digital Production calls it a "native MCP server in
  DaVinci Resolve Studio"; Blackmagic's readme does not mention it. [Reported] So coding agents cannot drive the Free version
  this way.
- Consequence: a design that auto-imports or replaces clips by script must not be a dependency.

### Other Free limits [Official]

Output up to Ultra HD, timelines up to 60 fps, one processing GPU. AI Speed Warp is Studio-only.

Resolve asks for 16 GB RAM, or 32 GB when using Fusion. This machine meets only the first figure.

### Processing order [Official: Resolve manual]

`Source -> Clip Attributes -> Fusion -> Edit Inspector -> Edit plugins -> Color`

- Edit page retiming is **not** carried into the Fusion page.
- The Fusion page can access the **entire** source clip; its render range equals the timeline duration.
- OFX filters on Edit clips can be render cached individually (Render Cache OFX Filter).
- Render in Place bakes effects into a new media file and can be reversed.

## 3. OpenFX capabilities relevant to retiming

### What an OFX filter can do

- Blackmagic ships `TemporalBlurPlugin` and `RandomFrameAccessPlugin`, whose render function calls
  `fetchImage(time +/- n)`. Fetching neighbouring frames is a supported pattern. [Official]

### What an OFX filter cannot do

- It cannot change the duration of its timeline clip. Duration belongs to the host.

### The OFX Retimer context

- It exists in the headers, and would pass a fractional `SourceTime`. [Official]
- `rife-ofx` probed it: Resolve ignored the context and never supplied `SourceTime`. [Reported]
- Blackmagic's README describes only Filter and Transition. We treat Retimer as unavailable, and
  Phase 1 repeated the probe: Resolve 21.2.2 Free does not offer Retimer. [Measured]

### Blackmagic's private properties (the key finding)

`ofxImageEffectExt.h`, in the installed kit, defines: [Official]

| Property | Meaning |
|---|---|
| `OfxImageEffectPropSrcFrame` | integer source frame being rendered (render arguments) |
| `OfxImageEffectPropSrcFilePath` | path of the source media (effect instance) |
| `OfxImageEffectPropResolvePage` | "Edit", "Color" or "Fusion" |
| `kOfxImageClipPropThumbnail` | the clip is being rendered for a thumbnail |

Gyroflow's plugin reads `SrcFrame`, and its source comment says Resolve supplies it with "retimed and
conformed clips included". [Reported] `rife-ofx` does not use it, and had to infer the cadence from
pixels instead.

`SrcFrame` is an integer and covers only the frame being rendered. It does not give the fractional
position, which the plugin has to reconstruct (see ARCHITECTURE.md). Confirmed in Resolve 21.2.2 Free for constant speeds, a ramp
and reverse, where neighbouring fetches return consecutive source frames (HOST_PROBE.md). [Measured]

The C++ support library does not wrap these properties; they must be read through the property suite.

## 4. Existing implementations

### Gyom03/rife-ofx (MIT, Windows, ncnn + Vulkan)

The closest precedent. Six RIFE v4 models, tested on an RTX 3080 with Resolve Free. [Reported]

Useful findings from its documentation: [Reported]

- Resolve conforms the clip to the timeline rate **before** the filter sees it. A 50 fps clip on a
  60 fps timeline arrives with one exact duplicate every six frames.
- Clip ranges are clip-local (`0..1999`) while render time is global (`6975`), so the clip's start on
  the render axis is not exposed.
- Resolve renders the same time at several scales. A cache key must include the render scale.

Why we should not fork it:

- It converts frame rates; it has no slow motion or speed control.
- It reports "ambiguous" and stops interpolating when the media contains real duplicates, which is
  exactly what anime drawn on twos contains.
- It does not flip OFX's bottom-up images, so the network sees frames upside down. The CLI does not.
- It runs inference inside Resolve's process.

### carrapido/AnimeFlow (MIT, macOS, Metal)

Not usable here (Metal only), but it solves the anime half of the problem. Tested in the Fusion page of
Resolve Studio 20.3.1. [Reported]

- Finds the first frame of the current drawing and of the next one, then interpolates across the whole
  hold. Limits: longest repeat, repeat tolerance, and a "hold above" cut threshold.
- Compares block-averaged luma, which ignores grain.
- Provides Speed % and a keyframeable source Frame number.
- States that speed does not change the clip length.

### Gyroflow OpenFX (GPL-3.0)

Evidence for host behaviour only. **Do not copy its code**: GPL would bind this project.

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

## 5. The user's quality baseline [Measured]

- `RIFE.cmd` runs the CLI with **rife-v4.6** and a 2x, 4x or 8x multiplier.
- Flowframes was also used on 2026-12-30, and its installed ncnn model is **rife-v3.1**.
- The brief says the praised results came from the CLI, so v4.6 is the working baseline. **The user still
  needs to confirm this.**

CLI behaviour to remember when comparing: with `-n N*multiplier`, the tail frames clamp to the last source
frame, so the end of every clip contains repeats.

## 6. Benchmarks on the target GPU [Measured]

Synthetic `testsrc2` frames, 9 inputs, `-j 1:1:1`, Resolve closed. Cost per interpolated frame is the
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

Limits of these numbers: synthetic content, one run each, no Resolve competing for the GPU. Anime quality
was **not** evaluated, because no user footage was opened.

Example: 2 s of 24 fps footage at 25% speed needs about 144 generated frames, or roughly 80 s at 1080p.

## 7. Models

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

## 8. Licences

| Component | Licence | Effect |
|---|---|---|
| OpenFX headers and support library | BSD-3-Clause | may be vendored with the notice |
| rife-ncnn-vulkan | MIT | may be reused with the notice |
| ncnn | BSD-3-Clause plus bundled third-party terms | keep the notices |
| Practical-RIFE models | README: model downloads use the project's MIT licence | keep attribution; recheck any third-party ncnn conversion |
| rife-ofx, AnimeFlow | MIT | ideas and code reusable with attribution |
| Gyroflow plugins | GPL-3.0 | reference only |
| Installed FFmpeg | GPL build | development tool only; do not link or bundle |

Private use raises no obstacle. Recheck everything before any distribution.

## 9. Sources

- Installed kit: `%ProgramData%\Blackmagic Design\DaVinci Resolve\Support\Developer\`
- Installed manual and ReadMe: `C:\Program Files\Blackmagic Design\DaVinci Resolve\Documents\`
- https://www.blackmagicdesign.com/us/support/content/readme/59dd4eef1f4941c29fb8dc48b33f5c87
- https://documents.blackmagicdesign.com/SupportNotes/DaVinci_Resolve_Studio_21_Features.pdf
- https://digitalproduction.com/2026/09/08/resolve-21-1-adds-mcp-and-finally-gets-presets/
- https://openfx.readthedocs.io/en/main/Reference/ofxImageEffectContexts.html
- https://github.com/Gyom03/rife-ofx
- https://github.com/carrapido/AnimeFlow
- https://github.com/gyroflow/gyroflow-plugins
- https://github.com/nihui/rife-ncnn-vulkan
- https://github.com/hzwer/Practical-RIFE
- https://github.com/styler00dollar/VapourSynth-RIFE-ncnn-Vulkan
- https://github.com/Tencent/ncnn

Could not be read: the Blackmagic forum and the Neat Video site blocked automated access, and the RE:Vision
tutorials are video only. How Twixtor handles clip length in Resolve remains unconfirmed.
