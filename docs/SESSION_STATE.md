# Session state

Last updated: 2027-01-02

| | |
|---|---|
| Stage | Moved from DaVinci Resolve to After Effects (D-020). Phase 1: the probe effect is built and installed, but has not run in After Effects |
| Source code | engine, worker, client, conversion, cache, held drawings, and a probe effect; **no After Effects plugin with RIFE yet** |
| Build status | Release and Debug build cleanly; 9 of 9 tests pass in both |
| Working features | none in After Effects |
| Installed version | probe 0.1, copied to After Effects' plug-in folder on 2027-01-02, not yet loaded by After Effects; the old Resolve plugin is removed |
| Known bugs | RIFE smears the largest drawing changes |
| Current commit | run `git log -1` |

## Completed

- RIFE engine with current ncnn, without the Vulkan SDK (D-015); it matches the installed CLI
- Worker process, client, picture conversion, and recovery from failures (D-016)
- Result cache found by picture contents (D-017)
- Held drawings and cuts (D-018)
- After Effects studied on paper ([AFTER_EFFECTS.md](AFTER_EFFECTS.md))
- Probe effect, its timing and its pixel code, tested with a fake host; SDK terms read (D-021)
- Resolve version finished at 0.6, tagged `resolve-0.6`, and removed from the working tree (D-020)

## Dependencies

- Present: Git, Python, FFmpeg, After Effects 2026 (26.0), rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; `scripts/msvc_env.ps1` loads them
- `build/deps` (ignored by Git): ncnn 20261020 and rife-ncnn-vulkan a7532fc, from `scripts/get_deps.ps1`
- `build/deps/AfterEffectsSDK` (ignored by Git): Adobe's SDK 26.5, downloaded by the user

## Last successful tests

2027-01-02, after the removal of the Resolve parts: [Measured]

- 9 of 9 tests in Release and Debug, with the probe effect. `ae_probe` loads the finished plug-in into a fake After Effects.
- `compare_rife.py`, before the probe was added, passes as before: originals and engine frames exact, 60.89 dB at worst against the installed CLI, 0.62 s per new 1080p frame.

Earlier on 2027-01-02, in the Resolve version, for the parts that were kept: [Measured]

- An anime clip at 25%: RIFE frames agree with the CLI within the compression of the render. With the held-drawing smoothing, 1 of 208 steps was nearly still,
  against 84 without. Lines stay sharp, but the largest mouth changes smear for a few frames.
- A 28 fps phone clip at 25%: 241 RIFE frames without a failure, 0.75 s each. Face, clothes and background are clean in the frames viewed; a finger
  on a fast-moving hand breaks up.
- The worker, killed three times during a render, was replaced and all frames came out identical. With the host killed, no worker was left 0.7 s later.
- Model files cut in half are refused with a message.

## Waiting on the user

1. After Effects opened, for the probe test
2. Later: a few short anime clips (a cut, fast action, a pan behind a held character)

## Exact next task

1. With After Effects open, check that it loads the probe.
2. Run the steps and the exit test in AFTER_EFFECTS.md, then the other cases in DEVELOPMENT_PLAN.md, phase 1.
3. If After Effects does not load the probe, suspect the interface version of SDK 26.5 first. Stop if After Effects does not keep every composition frame.
