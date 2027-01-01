# Session state

Last updated: 2027-01-01

| | |
|---|---|
| Stage | Phase 1: step 1a complete, step 1b not started |
| Source code | test plugin 0.1 with one brightness control; no interpolation |
| Build status | Release and Debug build cleanly; 2 of 2 tests pass in both |
| Working features | loading, Test Brightness and rendering, in Resolve 21 Free (Edit and Deliver pages) |
| Known bugs | none |
| Current commit | run `git log -1` |

## Completed

- Machine, tools, GPU and Resolve installation inspected
- OpenFX kit, Resolve manual and three existing OFX plugins studied
- RIFE benchmarked on the target GPU and CPU with synthetic frames
- Phase 0 documents written
- Repository published at https://github.com/warrenCorre/RIFE_MOTION_FX (public)
- Visual Studio Build Tools 2022 installed and tested
- Step 1a code: CMake project, plugin, unit test, mini host test, build, install and test-clip scripts
- Step 1a check in Resolve: installed, applied, adjusted and rendered by the user

## Current architecture

Only the plugin shell exists (`src/plugin`, `src/core`). The rest is proposed: Resolve's own speed
tools set the timing; the plugin replaces repeated frames with RIFE frames made by a separate worker process. See ARCHITECTURE.md.

## Dependencies

- Present: Git, Python, FFmpeg, Resolve 21.2.2 Free, OpenFX kit, rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; first run
  `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`
- Possibly needed for Phase 2: Vulkan SDK

## Last successful tests

2027-01-01, in Resolve 21 Free: the effect is listed under Open FX and its slider changes the viewer picture. A render
of the 240-frame test clip at Test Brightness 3.132 has 240 frames and no visible watermark in the frames viewed
(0, 100 and 239). Their grey background went from 64 to 200, as expected (64 x 3.132 = 200.4).
Finding: the Effects search covers only the selected section, so select Open FX before searching.
Finding: Resolve adds its own "Use Alpha" checkbox below our controls.

2027-01-01: `scripts\build.ps1`, Release and Debug. The plugin loads in the mini host, describes itself, reports
identity at brightness 1, renders correct pixels at 2, and returns errors for a missing or wrong-format source.

2027-01-01: a throwaway x64 C++17 DLL that includes the kit's `ofxCore.h` built with CMake and Ninja at `/W4 /WX`
and loaded from Python. This proves the toolchain only, not a plugin.

2027-01-01: the installed CLI with rife-v4.6 at 540p, 720p and 1080p on the GPU. About 0.56 s per generated
1080p frame.

## Waiting on the user

1. Confirmation that rife-v4.6 through `RIFE.cmd` is the quality baseline (Flowframes used rife-v3.1)
2. Later, for Phase 3: a few short anime clips

## Exact next task

Step 1b of DEVELOPMENT_PLAN.md, the host probe: log what Resolve gives the plugin, starting with P1 to P5. Do not
integrate RIFE before the Phase 1 gate.
