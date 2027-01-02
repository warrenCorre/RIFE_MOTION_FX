# RIFE Motion FX

A personal After Effects effect that aims to make slow motion smooth using RIFE AI frame interpolation, running entirely on the local
machine.

**Status: no usable plugin yet.** The RIFE worker, its client and the detection of held anime drawings are built and tested outside After Effects.
A first test effect, without RIFE, is built but has not run in After Effects. See [docs/SESSION_STATE.md](docs/SESSION_STATE.md).

The project began as a DaVinci Resolve plugin. Its last version, 0.6, is kept under the Git tag `resolve-0.6`.

## Target

- After Effects 2026, Windows 11 x64
- AMD integrated graphics through Vulkan; no NVIDIA card needed
- Offline quality: about 0.6 to 0.9 s per generated 1080p frame on the target machine, so a first preview is slow

## Requirements for development

| Tool | Where from |
|---|---|
| Git, Python, FFmpeg | installed separately |
| Visual Studio Build Tools 2022: C++, Windows SDK, CMake, Ninja | Microsoft |
| ncnn and rife-ncnn-vulkan sources | `scripts\get_deps.ps1`; no Vulkan SDK needed |
| rife-v4.6 model | an existing rife-ncnn-vulkan download |
| After Effects SDK 26.5 | Adobe, with an Adobe sign-in; unpack it into `build\deps\AfterEffectsSDK`. Needed for the plugin only, and never part of this repository |

## Build

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1` configures, builds and runs the tests; add `-Config Debug` or `-Clean` as needed. The RIFE engine is built too if
`scripts\get_deps.ps1` has been run before; that takes about ten minutes.

Then choose the RIFE model, once (any folder with a v4 `flownet.param` and `flownet.bin`; tested with rife-v4.6):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\set_model.ps1 "<folder>\rife-v4.6"
```

Install the plugin with After Effects closed; `-Uninstall` removes it again. Windows asks for administrator approval.

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install.ps1
```

## Documentation

- [After Effects: feasibility and first step](docs/AFTER_EFFECTS.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Technical limitations](docs/TECHNICAL_LIMITATIONS.md)
- [Development plan](docs/DEVELOPMENT_PLAN.md)
- [Decisions](docs/DECISIONS.md)
- [Research and benchmarks](docs/RESEARCH.md)
- [Instructions for coding agents](AGENTS.md)
