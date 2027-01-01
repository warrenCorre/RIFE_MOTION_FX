# Instructions for coding agents

RIFE Motion FX is a personal, local-only OpenFX plugin for DaVinci Resolve 21 **Free** on Windows 11. It makes
slow motion smooth with RIFE. It is not a standalone converter.

## Start here

1. `docs/SESSION_STATE.md`: where things stand and the exact next task
2. `docs/ARCHITECTURE.md` and `docs/DECISIONS.md`
3. `docs/TECHNICAL_LIMITATIONS.md` before promising any feature
4. `docs/DEVELOPMENT_PLAN.md`: phases and their exit tests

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

No build exists yet. Phase 1 adds the commands here and in `README.md`.

## Ending a session

Update `docs/SESSION_STATE.md`, record decisions in `docs/DECISIONS.md`, make the documents match the code, and
commit completed milestones with a clear message.
