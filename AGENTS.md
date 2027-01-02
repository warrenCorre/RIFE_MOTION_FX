# Instructions for coding agents

RIFE Motion FX is a personal, local-only OpenFX plugin for DaVinci Resolve 21 **Free** on Windows 11. It makes
slow motion smooth with RIFE. It is not a standalone converter.

## Start here

1. `docs/SESSION_STATE.md`: where things stand and the exact next task
2. `docs/ARCHITECTURE.md` and `docs/DECISIONS.md`
3. `docs/TECHNICAL_LIMITATIONS.md` before promising any feature
4. `docs/DEVELOPMENT_PLAN.md`: phases and their exit tests
5. `docs/HOST_PROBE.md`: the current probe, its log and how to run it

## Rules

- Inspect before changing. Never discard uncommitted work or use destructive Git commands without approval.
- Ask the user before installing software, downloading model weights, or changing system settings.
- Work only in this repository. Treat the user's RIFE, Flowframes and Resolve folders as read-only.
- Installing the plugin may write only our own bundle under `C:\Program Files\Common Files\OFX\Plugins`.
- One milestone at a time. Build and test each change before building on it.
- Never claim something works without testing it. Label features implemented, partial, planned or unsupported.
- Keep the evidence labels from `docs/RESEARCH.md`. Do not turn [Reported] into fact.
- Never silently change model, resolution or interpolation method.
- No cloud services, paid APIs, CUDA dependency, or dependency on Resolve scripting.
- Do not copy GPL code (Gyroflow). Keep notices for MIT and BSD code.
- Never add AI co-author or attribution lines to commits or pull requests.
- This repository is public. Commit with the GitHub no-reply address set in this clone's Git config; a new clone needs
  it set again. Never put the user's personal email address in commits or files.

## Hardware limits

Ryzen 7 5825U, integrated Radeon, 16 GB shared RAM. One inference at a time. Large buffers need an explicit
byte budget: a 1080p float RGBA frame is 32 MB. Quality comes before speed.

## Code conventions (from Phase 1)

- C++17, CMake, MSVC x64, warnings at `/W4`
- No exceptions or C++ objects across the OFX or process boundary
- Timing logic stays in pure functions with unit tests, free of OFX types
- Flip images vertically for inference: OFX is bottom-up
- Cache keys include the render scale
- On failure, output the original frame and report it

## Build and test

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1` configures, builds and runs the tests; add `-Config Debug` or `-Clean` as needed. Close Resolve, then:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install.ps1
```

Windows asks for administrator approval. `install.ps1 -Uninstall` removes the plugin. `make_test_clip.ps1` makes a
clip with visible frame numbers in `build\test-media`.

The RIFE engine needs `scripts\get_deps.ps1` once (about 25 MB of downloads, ten minutes of building) and is built in Release only.
`python tools\compare_rife.py <RIFE folder>` checks it against the installed CLI, alone and through the plugin and worker; run it after
any change to the engine, worker, client, picture conversion, ncnn or model.

The installed plugin finds the model through `scripts\set_model.ps1 <model folder>`, once per computer.

Tests: `frames` and `frame_code` check the pixel code; `drawings` checks held drawings and cuts; `media_rate` checks the frame rate reader; `timing` and `result_cache` check Mode 1's position and the cache; `worker_client` stages worker failures with a fake worker;
`plugin_in_mini_host` loads the built plugin in a small fake host, also with the fake worker. The fake host
proves nothing about Resolve's own behaviour. Always check changes in Resolve too.

## Ending a session

Update `docs/SESSION_STATE.md`, record decisions in `docs/DECISIONS.md`, make the documents match the code, and
commit completed milestones with a clear message.
