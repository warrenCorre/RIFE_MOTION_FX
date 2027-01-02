# Session state

Last updated: 2027-01-02

| | |
|---|---|
| Stage | Moved from DaVinci Resolve to After Effects (D-020). Phase 1, the After Effects probe, has not started |
| Source code | engine, worker, client, conversion, cache, held drawings; **no After Effects plugin yet** |
| Build status | Release and Debug build cleanly; 6 of 6 tests pass in both |
| Working features | none in After Effects |
| Installed version | nothing in After Effects. The old Resolve plugin 0.6 was still in `C:\Program Files\Common Files\OFX\Plugins`; the user was given the command to remove it |
| Known bugs | RIFE smears the largest drawing changes |
| Current commit | run `git log -1` |

## Completed

- RIFE engine with current ncnn, without the Vulkan SDK (D-015); it matches the installed CLI
- Worker process, client, picture conversion, and recovery from failures (D-016)
- Result cache found by picture contents (D-017)
- Held drawings and cuts (D-018)
- After Effects studied on paper ([AFTER_EFFECTS.md](AFTER_EFFECTS.md))
- Resolve version finished at 0.6, tagged `resolve-0.6`, and removed from the working tree (D-020)

## Dependencies

- Present: Git, Python, FFmpeg, After Effects 2026 (26.0), rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; `scripts/msvc_env.ps1` loads them
- `build/deps` (ignored by Git): ncnn 20261020 and rife-ncnn-vulkan a7532fc, from `scripts/get_deps.ps1`
- **Missing:** the After Effects SDK. Adobe asks for a sign-in, so the user downloads it

## Last successful tests

2027-01-02, after the removal of the Resolve parts: [Measured]

- 6 of 6 tests in Release and Debug.
- `compare_rife.py` passes as before: originals and engine frames exact, 60.89 dB at worst against the installed CLI, 0.62 s per new 1080p frame.

Earlier on 2027-01-02, in the Resolve version, for the parts that were kept: [Measured]

- An anime clip at 25%: RIFE frames agree with the CLI within the compression of the render. With the held-drawing smoothing, 1 of 208 steps was nearly still,
  against 84 without. Lines stay sharp, but the largest mouth changes smear for a few frames.
- A 28 fps phone clip at 25%: 241 RIFE frames without a failure, 0.75 s each. Face, clothes and background are clean in the frames viewed; a finger
  on a fast-moving hand breaks up.
- The worker, killed three times during a render, was replaced and all frames came out identical. With the host killed, no worker was left 0.7 s later.
- Model files cut in half are refused with a message.

## Waiting on the user

1. The After Effects SDK for version 26, downloaded from https://developer.adobe.com/after-effects/ after signing in
2. Later: a few short anime clips (a cut, fast action, a pan behind a held character)

## Exact next task

1. When the SDK is there, read its licence, and check that it allows this use.
2. Put it in `build\deps\AfterEffectsSDK` and build the minimal probe effect described in AFTER_EFFECTS.md.
3. Run the exit test there. Stop if After Effects does not keep every composition frame.
