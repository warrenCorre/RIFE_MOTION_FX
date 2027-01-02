# Technical limitations

Evidence labels are defined in RESEARCH.md. What After Effects (AE) itself allows is in [AFTER_EFFECTS.md](AFTER_EFFECTS.md), with the open questions.

## Confirmed

| Limitation | Evidence | Response |
|---|---|---|
| 1080p costs about 0.56 s per generated frame, 0.75 s with everything around it | [Measured] | Cache; no real-time playback of new frames |
| Models before v4 only generate the midpoint | [Measured] | Retiming uses v4 models only |
| Generated frames have 8 bits per channel | [Official: source] | Upstream RIFE code only accepts 8-bit input; original frames keep full precision. Higher precision needs our own input and output steps (Phase 5) |
| Phones record at an uneven rate, for example 28.0099 fps on average | [Measured] | Do not assume that a clip has one of the usual rates |
| The compiler, CMake and Ninja are not on PATH | [Measured] | The scripts run `vcvars64.bat` first |

## Hardware

- **Shared memory.** AE with its preview, Windows and RIFE compete for 15.4 GB.
- **Shared GPU.** AE and inference compete for one integrated GPU. One inference at a time.
- **4K.** About four times the pixels of 1080p, so an estimated 2 s or more per frame. Windows resets a GPU
  whose single task runs too long (about 2 s by default), so 4K is unsupported until tested.
- **CPU fallback** is not connected. With the CLI it works, but is slower and peaked above 1.7 GB at 1080p.

## Interpolation quality

These come from the technique and no setting removes them completely:

- **Scene cuts** must be held, not interpolated. The held-drawing detection does that; without it, RIFE blends across a cut. Detection will
  sometimes be wrong in both directions: a cut between two similar shots can be missed.
- **Held drawings** look frozen unless interpolated across the whole hold. Doing that changes the animator's
  timing, so it must be optional. The movement is spread over at most 4 source frames.
- **Large jumps** between drawings, smears, impact frames, motion lines and crossing characters can warp or
  ghost. Seen on real clips: the largest mouth changes smear for a few frames, and a finger on a fast hand breaks up. [Measured]
- **Layers on different cadences.** A panning background on ones behind a character on twos never looks like a
  repeat, so the character can still stutter. Slow camera moves, up to about 12 pixels per frame at 1080p, are allowed for.
- **Text and overlays** can wobble.

## Not planned

Real-time AI playback, a custom curve editor, HDR or log processing in early versions, training a model, and
any cloud service.
