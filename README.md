# RIFE Motion FX

A personal DaVinci Resolve effect that aims to make slow motion smooth using RIFE AI frame interpolation, running
entirely on the local machine.

**Status: research finished, no plugin exists yet.** See [docs/SESSION_STATE.md](docs/SESSION_STATE.md).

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

Build and installation instructions will be added when there is something to build.

## Documentation

- [Research and benchmarks](docs/RESEARCH.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Technical limitations](docs/TECHNICAL_LIMITATIONS.md)
- [Development plan](docs/DEVELOPMENT_PLAN.md)
- [Decisions](docs/DECISIONS.md)
- [Instructions for coding agents](AGENTS.md)
