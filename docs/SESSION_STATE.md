# Session state

Last updated: 2027-01-02

| | |
|---|---|
| Stage | Phase 1: step 1a complete; step 1b cases 1 to 6 measured in Resolve, cases 7 and 8 open |
| Source code | plugin 0.2, the host probe; no interpolation |
| Build status | Release and Debug build cleanly; 3 of 3 tests pass in both |
| Working features | in Resolve 21 Free, checked with 0.1: loading, Test Brightness, rendering |
| Installed version | 0.2, the probe; works in Resolve |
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
- Step 1b probe, readable test clip and `read_codes` tool (HOST_PROBE.md)
- Step 1b cases 1 to 3 (100%, 51%, 25%) rendered by the user and analysed
- Step 1b cases 4 to 6 (ramp, reverse, trimmed) rendered and analysed

## Current architecture

Only the plugin shell exists (`src/plugin`, `src/core`). The rest is proposed: Resolve's own speed
tools set the timing; the plugin replaces repeated frames with RIFE frames made by a separate worker process. The probe
showed that the planned way of finding the timing does not work. See ARCHITECTURE.md and HOST_PROBE.md.

## Dependencies

- Present: Git, Python, FFmpeg, Resolve 21.2.2 Free, OpenFX kit, rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; first run
  `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`
- Possibly needed for Phase 2: Vulkan SDK

## Last successful tests

2027-01-02, probe 0.2 in Resolve 21 Free: a 1466-frame render of a ramp, a reversed clip and a trimmed clip agrees with the log
on every frame. At constant speed the source position is `time * speed`, also when trimmed.

2027-01-02, probe 0.2 in Resolve 21 Free: a 720-frame render of three clips has the expected source frame in every position.
`SrcFrame` is correct at each speed; neighbouring fetches return consecutive source frames; Retimer is not offered; the
helper process works from inside Resolve.

2027-01-01, probe 0.2 in the mini host, Release and Debug: a simulated 25% clip is logged with the right frame numbers
before, at and after the current time; cancelling stops the delay; the helper process answers and exits.

2027-01-01: `read_codes` read all 240 frames of the probe clip correctly at 1080p and 480x270, and marked a blend of two
frames as a blend.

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

Decide the Phase 1 gate: how the plugin learns the exact position between two source frames. At constant speed it needs only
the speed. Candidates: work it out from the clip's range, the media's frame count and `SrcFrame`; or a Speed % control that the
user sets to match the clip, checked against `SrcFrame`. Ramps need a separate answer, or wait for Phase 4. Update ARCHITECTURE.md and
DECISIONS.md. Cases 7 and 8 (Color page, slow renders) are open; slow renders matter before RIFE is connected. Do not
integrate RIFE before the gate.
