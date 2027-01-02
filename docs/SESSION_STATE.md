# Session state

Last updated: 2027-01-02

| | |
|---|---|
| Stage | Phase 2, steps 1 to 3 done; next is step 4, the worker process |
| Source code | plugin 0.2, the host probe; RIFE engine with a test tool, not connected to the plugin |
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
- Phase 1 gate: Mode 1 at constant speed, position calculated from the speed (D-013)
- Fake host corrected to return consecutive source frames, as Resolve does; 3 of 3 tests pass in Release and Debug
- Step 1b cases 8 and 9 (3 s per frame, 30 fps media) rendered by the user and analysed (D-014)
- RIFE engine (`src/worker/engine.*`) built with current ncnn without the Vulkan SDK (D-015)
- `tools/rife_frames.cpp` and `tools/compare_rife.py`: our engine matches the installed CLI

## Current architecture

The plugin shell (`src/plugin`, `src/core`) and the RIFE engine (`src/worker`) exist separately. The rest is designed, not built: Resolve's Change
Clip Speed sets the length; the plugin calculates each frame's position from a Speed % control and fills in RIFE frames made by a
separate worker process. See ARCHITECTURE.md.

## Dependencies

- Present: Git, Python, FFmpeg, Resolve 21.2.2 Free, OpenFX kit, rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; first run
  `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`
- `build/deps` (ignored by Git): ncnn 20261020 and rife-ncnn-vulkan a7532fc, from `scripts/get_deps.ps1`. No Vulkan SDK needed.

## Last successful tests

2027-01-02, `compare_rife.py`: 12 generated frames at 1080p and 1000x562, rife-v4.6, 60.9 to 65.7 dB against the installed CLI.
Synthetic frames only. About 0.65 s per 1080p frame on battery, the same as the CLI. The first model load took 7.3 s, a later one 1 s.

2027-01-02, probe 0.2 in Resolve 21 Free: 3-second frames are tolerated and exported correctly; 30 fps media on a 24 fps timeline follows
`time * speed * 30 / 24`. All 720 frames of the render are as expected.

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

Phase 2 step 4, in this order:

1. Worker process: named pipe for commands, shared memory for pictures, model folder as a setting. Test it without Resolve,
   including a killed worker, a time-out and a wrong message.
2. Plugin side: start and restart the worker, flip the picture (OFX is bottom-up), convert float RGBA to 8-bit BGR and back, keep alpha.
   Output the original frame on any failure.
3. Allow for the first model load: 7.3 s was measured once.
4. Upstream ignores GPU errors during inference. Detect them, for example by checking for an unchanged output buffer.

The model is read from the user's rife-v4.6 folder for now. Case 7 (Color page) is open and does not block Phase 2.
