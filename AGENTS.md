# Instructions for coding agents

RIFE Motion FX is a personal, local-only effect plugin for Adobe After Effects 2026 (AE) on Windows 11. It makes
slow motion smooth with RIFE. It is not a standalone converter. Until 2027-01-02 it was a DaVinci Resolve plugin; that version is in the tag `resolve-0.6`.

## Start here

1. `docs/SESSION_STATE.md`: where things stand and the exact next task
2. `docs/AFTER_EFFECTS.md`: what is known about AE, the open questions and the first step
3. `docs/ARCHITECTURE.md` and `docs/DECISIONS.md`
4. `docs/TECHNICAL_LIMITATIONS.md` before promising any feature
5. `docs/DEVELOPMENT_PLAN.md`: phases and their exit tests

## Rules

- Inspect before changing. Never discard uncommitted work or use destructive Git commands without approval.
- Ask the user before installing software, downloading SDKs or model weights, or changing system settings.
- Work only in this repository. Treat the user's RIFE, Flowframes and After Effects folders, and their projects and media, as read-only.
- Installing the plugin may write only our own folder below AE's plug-in folder.
- One milestone at a time. Build and test each change before building on it.
- Never claim something works without testing it. Label features implemented, partial, planned or unsupported.
- Judge playback by the pictures in a recording of the viewer. A frame counter once said 24 fps while 7 pictures per second were shown.
- Keep the evidence labels from `docs/RESEARCH.md`. Do not turn [Reported] into fact.
- Never silently change model, resolution or interpolation method.
- No cloud services, paid APIs or CUDA dependency.
- Do not copy GPL code (Gyroflow). Keep notices for MIT and BSD code.
- Never commit files of Adobe's SDK or copy its sample code (D-021).
- Never add AI co-author or attribution lines to commits or pull requests.
- This repository is public. Commit with the GitHub no-reply address set in this clone's Git config; a new clone needs
  it set again. Never put the user's personal email address in commits or files.

## Hardware limits

Ryzen 7 5825U, integrated Radeon, 16 GB shared RAM. One inference at a time. Large buffers need an explicit
byte budget: a 1080p float RGBA frame is 32 MB. Quality comes before speed.

## Code conventions

- C++17, CMake, MSVC x64, warnings at `/W4`
- No exceptions or C++ objects across the plugin or process boundary
- Timing logic stays in pure functions with unit tests, free of AE types
- `core`, `client` and `worker` know nothing about the host
- Flip images vertically for inference where they are bottom-up
- On failure, output the original frame and report it

## Build and test

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1` configures, builds and runs the tests; add `-Config Debug` or `-Clean` as needed. `make_test_clip.ps1` makes a
clip with visible frame numbers in `build\test-media`; `read_codes` reads them back from a render.

The RIFE engine needs `scripts\get_deps.ps1` once (about 25 MB of downloads, ten minutes of building) and is built in Release only.
`python tools\compare_rife.py <RIFE folder>` checks it against the installed CLI, alone and through the conversion, client and worker; run it after
any change to these, ncnn or the model.

The model is set through `scripts\set_model.ps1 <model folder>`, once per computer.

Tests: `frames` and `frame_code` check the pixel code; `drawings` checks held drawings and cuts; `result_cache` the cache; `worker_client` stages worker failures
with a fake worker; `rife` runs conversion, cache, client and fake worker together; `retime` and `argb` check positions and AE's pixel formats;
`ae_probe` loads the finished plug-in into a fake AE. None of them shows how AE itself behaves.

The plug-in needs Adobe's SDK in `build\deps\AfterEffectsSDK`. `scripts\install.ps1` installs it with AE closed; its log is `%LOCALAPPDATA%\RIFEMotionFX\ae_probe_*.log`.

## Ending a session

Update `docs/SESSION_STATE.md`, record decisions in `docs/DECISIONS.md`, make the documents match the code, and
commit completed milestones with a clear message.
