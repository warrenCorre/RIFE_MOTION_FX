# Session state

Last updated: 2027-01-01

| | |
|---|---|
| Stage | Phase 0 complete; Phase 1 not started |
| Source code | none |
| Build status | nothing to build yet; compiler installed and tested |
| Working features | none |
| Known bugs | none |
| Current commit | run `git log -1` |

## Completed

- Machine, tools, GPU and Resolve installation inspected
- OpenFX kit, Resolve manual and three existing OFX plugins studied
- RIFE benchmarked on the target GPU and CPU with synthetic frames
- Phase 0 documents written
- Repository published at https://github.com/warrenCorre/RIFE_MOTION_FX (public)
- Visual Studio Build Tools 2022 installed and tested

## Current architecture

Proposed only. Resolve's own speed tools set the timing; the plugin replaces repeated frames with RIFE frames
made by a separate worker process. See ARCHITECTURE.md.

## Dependencies

- Present: Git, Python, FFmpeg, Resolve 21.2.2 Free, OpenFX kit, rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; first run
  `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`
- Possibly needed for Phase 2: Vulkan SDK

## Last successful tests

2027-01-01: a throwaway x64 C++17 DLL that includes the kit's `ofxCore.h` built with CMake and Ninja at `/W4 /WX`
and loaded from Python. This proves the toolchain only, not a plugin.

2027-01-01: the installed CLI with rife-v4.6 at 540p, 720p and 1080p on the GPU. About 0.56 s per generated
1080p frame. No test has been run inside Resolve.

## Waiting on the user

1. Confirmation that rife-v4.6 through `RIFE.cmd` is the quality baseline (Flowframes used rife-v3.1)
2. Launch Resolve once and finish its first-run setup
3. Later, for Phase 3: a few short anime clips

## Exact next task

Do step 1a of DEVELOPMENT_PLAN.md: a minimal OFX plugin that loads in Resolve 21.2.2 Free. Then
step 1b, the host probe. Do not integrate RIFE before the Phase 1 gate.
