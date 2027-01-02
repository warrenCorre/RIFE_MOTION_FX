# RIFE Motion FX

A personal DaVinci Resolve effect that aims to make slow motion smooth using RIFE AI frame interpolation, running
entirely on the local machine.

**Status: in development. Version 0.4 fills in the frames of a clip at a constant speed with RIFE. In DaVinci Resolve 21 Free it matched the
rife-ncnn-vulkan tool on a real clip at 25%. Version 0.5 adds Smooth Held Drawings for anime, which works in Resolve on the same clip. Version 0.6 reads the clip's frame rate from its file; it works
in Resolve on one 28 fps phone clip.** See [docs/SESSION_STATE.md](docs/SESSION_STATE.md).

## Intended use

1. Slow a clip with Resolve's Change Clip Speed, at one constant speed.
2. Set its Retime Process to Nearest.
3. Drag RIFE Motion FX onto the clip and enter the same speed in Speed %. Leave Clip Frame Rate on Automatic: it reads the clip's
   own rate from MP4 and MOV files. For other files, choose the rate there if it differs from the timeline's, or choose Other and type it.
   An effect added with 0.5 or earlier may keep its old setting, so set it to Automatic once.
4. For anime, turn on Smooth Held Drawings: it spreads each movement over the 2 or 3 frames a drawing is held, and does not blend across
   cuts.
5. For smooth playback in the timeline, right-click the clip and choose Render in Place. Do this last: the result is a new video file. Resolve's
   render cache is no substitute, because it keeps only one picture per original frame.
6. Export. Leave "Use render cached images" off.

Resolve does not tell the plugin the clip's speed, which is why it is entered twice. If the two do not match, the plugin shows Resolve's
own frames and says so. Speed ramps and reverse do the same for now; ramps are planned, with keyframes inside the plugin.

## Target

- DaVinci Resolve 21 Free, Windows 11 x64
- AMD integrated graphics through Vulkan; no NVIDIA card needed
- Offline quality, not real-time playback: about 0.6 to 0.9 s per generated 1080p frame on the target machine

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

Then choose the RIFE model, once (any folder with a v4 `flownet.param` and `flownet.bin`; tested with rife-v4.6):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\set_model.ps1 "<folder>\rife-v4.6"
```

`install.ps1` asks for administrator approval. `install.ps1 -Uninstall` removes the plugin. `make_test_clip.ps1` makes a
clip with visible frame numbers in `build\test-media`.

## Documentation

- [Research and benchmarks](docs/RESEARCH.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Technical limitations](docs/TECHNICAL_LIMITATIONS.md)
- [Development plan](docs/DEVELOPMENT_PLAN.md)
- [Decisions](docs/DECISIONS.md)
- [After Effects feasibility](docs/AFTER_EFFECTS.md)
- [Instructions for coding agents](AGENTS.md)
