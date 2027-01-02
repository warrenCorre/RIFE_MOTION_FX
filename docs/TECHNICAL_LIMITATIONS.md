# Technical limitations

Evidence labels are defined in RESEARCH.md.

## Confirmed

| Limitation | Evidence | Response |
|---|---|---|
| An OFX filter cannot change its clip's duration | OpenFX design | Resolve's speed tools own duration (Mode 1) |
| Scripting API is Studio-only from 21.1 | [Official] | No feature may depend on scripting |
| Free: output up to UHD, timelines up to 60 fps | [Official] | Target 24 to 60 fps timelines |
| Edit page retiming does not reach the Fusion page | [Official] | Mode 1 targets the Edit page |
| 1080p costs about 0.56 s per generated frame | [Measured] | Cache or render; no real-time playback |
| Models before v4 only generate the midpoint | [Measured] | Retiming uses v4 models only |
| Upstream engine input and output are 8-bit | [Official] | Accept first, improve later |
| Fetching other times returns consecutive source frames, not the slowed stream | [Measured] | The position is calculated from the speed (D-013) |
| `SrcFrame` is whole and covers only the frame being rendered | [Measured] | The user enters the speed; automatic only for some clips |
| Generated frames have 8 bits per channel | [Official: source] | Upstream RIFE code only accepts 8-bit input; original frames keep full precision. Higher precision needs our own input and output steps (Phase 5) |
| Resolve hides the media's own frame rate | [Measured] | Read from MP4 and MOV files from 0.6. For other files the user chooses or types it |
| 23.976 fps media on a 24 fps timeline drifts by 1 frame in 1000 | [Measured] | Works with "Same as timeline" for about the first 10 s of the media file at 25%; after that frames fail the check until Clip Frame Rate is set to 23.976 or Automatic (calculated) |
| Resolve's render cache keeps one picture per source frame | [Measured] | Cached playback is as choppy as without RIFE; exports without cached images are right. Render in Place, a compound clip or a plugin cache are to be tested |
| Resolve's speed ramps and curves cannot be followed | [Measured] | Original frames and a message; Mode 2 in Phase 4 |
| Resolve does not offer the OFX Retimer context | [Measured] | Filter context only |
| The compiler, CMake and Ninja are not on PATH | [Measured] | Run `vcvars64.bat` before building |

## Reported by others, to be reproduced in Phase 1

| Limitation | Source |
|---|---|
| The clip's start on the render time axis is not exposed | rife-ofx |
| Resolve conforms frame rate before the filter runs | rife-ofx |
| Source file path is unavailable on compound clips | Gyroflow documentation |

## Open questions

1. Does Edit page **speed change** reach the filter as repeated frames? **Answered:** only the current picture repeats;
   its neighbours are consecutive source frames.
2. Is `SrcFrame` supplied on the Edit page for retimed clips? **Answered:** yes, also in ramps
   and reverse.
3. Can a filter fetch frames outside the trimmed range (handles)? **Answered:** yes, at both
   ends.
4. Does Resolve tolerate a render call that takes a second or more, and does it cancel promptly? **Partly:** 3 s per frame is
   tolerated; no cancel was ever seen.
5. Does Resolve call render on several threads at once? **Not seen** on the Edit page.
6. How smooth do ramps look when run lengths are whole frames?
7. How much does inference slow down while Resolve is using the same GPU? **Answered** for one 25% render: hardly, 0.67 s per frame.
8. Does the worker start and communicate normally from inside Resolve? **Answered:** yes, and as fast as outside.
9. Where can the exact position between two source frames come from? At constant speed it is `time * speed`, so the exact
   speed is needed. Inside a ramp there is no answer yet.

Questions 1 to 3 and 9 settled the Phase 1 gate (D-013). New questions from it:

10. Can the plugin read the media's frame count, for automatic speed?
11. How does media with a different frame rate from the timeline arrive? **Answered:** as its own frames, stepped at
   `speed * media fps / timeline fps`; the media's rate is not supplied (D-014).
12. How far from the current frame can the plugin fetch? Measured up to 8 frames; ramps need more.

## Hardware

- **Shared memory.** Resolve, Windows and RIFE compete for 15.4 GB. Resolve recommends 32 GB for Fusion,
  so Fusion is not the main workflow.
- **Shared GPU.** Resolve and inference compete for one integrated GPU. One inference at a time.
- **4K.** About four times the pixels of 1080p, so an estimated 2 s or more per frame. Windows resets a GPU
  whose single task runs too long (about 2 s by default), so 4K is unsupported until tested.
- **CPU fallback** is not connected yet. With the CLI it works, but is slower and peaked above 1.7 GB at 1080p. It is a fallback, not a default.

## Interpolation quality

These come from the technique and no setting removes them completely:

- **Scene cuts** must be held, not interpolated. Smooth Held Drawings does that; without it, RIFE blends across a cut. Detection will
  sometimes be wrong in both directions: a cut between two similar shots can be missed.
- **Held drawings** look frozen unless interpolated across the whole hold. Doing that changes the animator's
  timing, so it must be optional. Smooth Held Drawings (0.5) does it, over at most 4 source frames.
- **Large jumps** between drawings, smears, impact frames, motion lines and crossing characters can warp or
  ghost. Slowing down fast footage makes this easier to see.
- **Layers on different cadences.** A panning background on ones behind a character on twos never looks like a
  repeat, so the character can still stutter. Slow camera moves, up to about 12 pixels per frame at 1080p, are allowed for.
- **Text and overlays** can wobble.

Duplicate detection reduces some problems. It does not guarantee artifact-free output.

## Not planned

Real-time AI playback, a custom curve editor, HDR or log processing in early versions, training a model, and
any cloud service.
