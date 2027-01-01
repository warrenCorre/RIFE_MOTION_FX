# Session state

Last updated: 2027-01-01

| | |
|---|---|
| Stage | Phase 0 complete; Phase 1 not started |
| Source code | none |
| Build status | nothing to build; no compiler installed |
| Working features | none |
| Known bugs | none |
| Current commit | run `git log -1` |

## Completed

- Machine, tools, GPU and Resolve installation inspected
- OpenFX kit, Resolve manual and three existing OFX plugins studied
- RIFE benchmarked on the target GPU and CPU with synthetic frames
- Phase 0 documents written

## Current architecture

Proposed only. Resolve's own speed tools set the timing; the plugin replaces repeated frames with RIFE frames
made by a separate worker process. See ARCHITECTURE.md.

## Dependencies

- Present: Git, Python, FFmpeg, Resolve 21.2.2 Free, OpenFX kit, rife-ncnn-vulkan CLI with models
- Missing for Phase 1: Visual Studio Build Tools with C++, CMake, Ninja, Windows SDK
- Possibly needed for Phase 2: Vulkan SDK

## Last successful tests

2027-01-01: the installed CLI with rife-v4.6 at 540p, 720p and 1080p on the GPU. About 0.56 s per generated
1080p frame. No test has been run inside Resolve.

## Waiting on the user

1. Approval to install Visual Studio Build Tools
2. Confirmation that rife-v4.6 through `RIFE.cmd` is the quality baseline (Flowframes used rife-v3.1)
3. Launch Resolve once and finish its first-run setup
4. Later, for Phase 3: a few short anime clips

## Exact next task

After approval, do step 1a of DEVELOPMENT_PLAN.md: a minimal OFX plugin that loads in Resolve 21.2.2 Free. Then
step 1b, the host probe. Do not integrate RIFE before the Phase 1 gate.
