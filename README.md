# RIFE Motion FX

A personal DaVinci Resolve effect that aims to make slow motion smooth using RIFE AI frame interpolation, running
entirely on the local machine.

**Status: a test plugin with one brightness control loads, works and renders in DaVinci Resolve 21 Free. There is no
frame interpolation yet. Version 0.2, which records how Resolve delivers frames, is built but not yet tried in
Resolve.** See [docs/SESSION_STATE.md](docs/SESSION_STATE.md).

## Intended use

1. Slow a clip with Resolve's own speed controls or retime curves.
2. Set its Retime Process to Nearest.
3. Drag RIFE Motion FX onto the clip.
4. Let Resolve cache it, or render.

This design still has to be proven inside Resolve, which is the purpose of Phase 1.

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
| Vulkan SDK | Phase 2, possibly not needed |

The OpenFX kit is used from the Resolve installation and is not part of this repository.

## Build and install

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1` configures, builds and runs the tests; add `-Config Debug` or `-Clean` as needed. Close Resolve, then:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install.ps1
```

Windows asks for administrator approval. `install.ps1 -Uninstall` removes the plugin. `make_test_clip.ps1` makes a
clip with visible frame numbers in `build\test-media`.

## Documentation

- [Research and benchmarks](docs/RESEARCH.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Technical limitations](docs/TECHNICAL_LIMITATIONS.md)
- [Development plan](docs/DEVELOPMENT_PLAN.md)
- [Decisions](docs/DECISIONS.md)
- [Instructions for coding agents](AGENTS.md)
