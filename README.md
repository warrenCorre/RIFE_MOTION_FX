# RIFE Motion FX

A personal DaVinci Resolve effect that aims to make slow motion smooth using RIFE AI frame interpolation, running
entirely on the local machine.

**Status: a test plugin with one brightness control loads, works and renders in DaVinci Resolve 21 Free. The RIFE
engine runs on its own and matches the rife-ncnn-vulkan tool, but it is not connected to the plugin yet, so the effect does no
interpolation. Version 0.2 records how Resolve delivers frames; constant speeds, a ramp,
reverse and a trimmed clip have been measured.** See [docs/SESSION_STATE.md](docs/SESSION_STATE.md).

## Intended use

1. Slow a clip with Resolve's Change Clip Speed, at one constant speed.
2. Set its Retime Process to Nearest.
3. Drag RIFE Motion FX onto the clip and enter the same speed.
4. Let Resolve cache it, or render.

This is the design chosen after measuring how Resolve delivers frames; it is not built yet. Speed ramps are planned for a
later phase, with keyframes inside the plugin.

## Target

- DaVinci Resolve 21 Free, Windows 11 x64
- AMD integrated graphics through Vulkan; no NVIDIA card needed
- Offline quality, not real-time playback: about half a second per generated 1080p frame on the target machine

## Requirements for development

| Tool | Needed from |
|---|---|
| Git, Python, FFmpeg | available |
| OpenFX kit (installed with Resolve) | available |
| Visual Studio Build Tools 2022: C++, Windows SDK, CMake, Ninja | available, needed from Phase 1 |
| ncnn and rife-ncnn-vulkan sources | Phase 2, fetched by `scripts\get_deps.ps1`; no Vulkan SDK needed |
| rife-v4.6 model | Phase 2, from an existing rife-ncnn-vulkan download |

The OpenFX kit is used from the Resolve installation and is not part of this repository.

## Build and install

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1` configures, builds and runs the tests; add `-Config Debug` or `-Clean` as needed. Close Resolve, then:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install.ps1
```

The RIFE engine is built too if `scripts\get_deps.ps1` has been run before; it takes about ten minutes.

`install.ps1` asks for administrator approval. `install.ps1 -Uninstall` removes the plugin. `make_test_clip.ps1` makes a
clip with visible frame numbers in `build\test-media`.

## Documentation

- [Research and benchmarks](docs/RESEARCH.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Technical limitations](docs/TECHNICAL_LIMITATIONS.md)
- [Development plan](docs/DEVELOPMENT_PLAN.md)
- [Decisions](docs/DECISIONS.md)
- [Instructions for coding agents](AGENTS.md)
