# Architecture

Status: **chosen at the Phase 1 gate on 2027-01-02 (D-013).** Mode 1 works in Resolve with a Speed % control (0.4).
Smooth Held Drawings (0.5) works in Resolve on one anime clip. Clip Frame Rate on Automatic (0.6) works in Resolve on one camera clip. Planned: automatic speed and Mode 2.
Evidence labels are defined in RESEARCH.md; the measurements are in HOST_PROBE.md.

## The central problem

An OFX filter cannot lengthen its clip, and Resolve does not offer the OFX Retimer context. [Measured]
So the plugin cannot simply "be Twixtor". Something else must own the clip's duration.

Resolve already does that well. Its weakness is only how it fills the gaps. The design is therefore:

> **Resolve owns time. The plugin owns the pixels in between.**

## What Resolve gives the plugin

On the Edit page, for an output frame at time `t`: [Measured]

- `SrcFrame`, the whole number of the source frame shown, also in ramps and in reverse
- the source pictures around it: fetching `t + k` returns source frame `SrcFrame + k`, also beyond a trim
- the clip's frame range, whose length is the slowed length of the whole media

It does not give the speed or the position between two source frames.

## Mode 1: Follow Resolve Speed (primary, Phase 2)

User workflow:

1. Slow the clip with Change Clip Speed, at one constant speed.
2. Set Retime Process to **Nearest**, so Resolve delivers original frames instead of blends.
3. Apply RIFE Motion FX and enter the same speed in **Speed %**.

How it works for a clip at 25%:

```text
Time                  100   101   102   103   104
Resolve shows          25    25    25    25    26
Position = t * speed   25  25.25  25.5  25.75  26
Plugin outputs         25   .25   .50   .75    26
```

For output time `t`:

1. `position = t * speed * (media fps / timeline fps)`; `s = floor(position)`; `timestep = position - s`
2. Check that `s` equals `SrcFrame`. If not, output the original frame and report it. The position may lie up to 0.02 outside the
   frame, because Resolve may round differently right at a source frame.
3. Output the original at timestep 0 (within 0.001), otherwise `RIFE(fetch(t), fetch(t + 1), timestep)`.

At Speed % 100, the default, the effect does nothing and does not complain: that is how it arrives on a clip that is already slow.

The frame-rate factor is 1 for media that matches the timeline. Resolve hides the media's own rate, but names
the source file, so **Clip Frame Rate** is on Automatic by default and reads it there (0.6, D-014, D-019):

1. Read the number of frames and their durations from the index of the MP4 or MOV file (`src/core/media_rate.*`). No picture is read; it
   takes a few milliseconds, once per file and session.
2. An even clip has one rate. Phones record unevenly, for example 28.0099 fps on average, and Resolve ran that clip at 28. [Measured]
   So whole numbers, the 1000/1001 rates and the average are tried, and the one that explains the clip's slowed length in Resolve is taken.
   That length covers the whole media file, so the choice does not depend on the frame or the order of rendering.
3. If the file cannot be read (MKV, WebM, image sequences), the timeline's rate is taken and the `SrcFrame` check decides as before. The
   message then names this cause. The user can choose a rate from the list, or Other and type one.

At Speed % 100, Automatic leaves the picture unchanged at any frame rate.

This is correct for trimmed clips, because `t` counts from the start of the media. Each frame is computed on its own, so the
result does not depend on the order in which Resolve renders.

Where both pictures are the same, at the end of the media or in a held drawing, the original is output. Speeds above 100% are not
offered.

### Held drawings (0.5, optional, off by default)

Anime shows most drawings for two or three frames, so the movement between neighbouring frames comes in jumps. With **Smooth Held
Drawings** on, step 3 joins drawings instead of frames:

1. Compare neighbouring source frames, up to 5 before and 6 after the current one, as pictures of about 480x270. Each 16-pixel block is
   matched within 3 pixels in every direction (12 at 1080p), so a drifting camera counts little. The change is the mean of the 1% of
   blocks that differ most, because a mouth is small.
2. A change is a **held drawing** when it is tiny, or when it is less than half of the change next to it. A fixed limit cannot work: in
   one scene held frames differed by 14, in another new drawings by 4. [Measured]
3. The output lies between the start of the current drawing and the start of the next one. A longer hold than 4 frames stays still, and
   its movement takes the last 4.
4. **Cuts:** when the typical block differs by more than 28 of 255 (less in dark shots), the drawing before the cut is shown until the cut.

The decision for each frame depends only on the frames around it, so every output frame of one drawing gets the same answer.

[Measured] on 1,900 frames of a TV episode and one 96-frame clip: drawings on twos and threes were found throughout, and all 21 cuts
identified by eye, with no false one. The limits were chosen on the same material, and only one dark cut was in it. Other shows, heavy
grain and filmed footage are untested. [Unverified]

Cost: about 100 ms more per 1080p frame.

### Automatic speed (after the Speed % control works)

`speed * frame-rate factor = media frames / range length`; with a factor of 1, the speed is that value rounded
to the simplest percentage that fits. Calculated against the rounding rule seen in the probe, which rests on one clip with an
uneven length:

| Speeds | Media length | Result |
|---|---|---|
| whole percentages | 100 frames or more | always exact |
| whole percentages | 24 to 48 frames | 19 to 45% of speeds have more than one answer |
| two decimals | 240 frames | exact for only 19% |

So automatic speed may be offered only where there is one answer, and Speed % remains for everything else. It also needs the
media's frame count, which Resolve does not supply. From 0.6 the plugin reads it from MP4 and MOV files, but does not use it for the speed yet.

### What the SrcFrame check catches

Run on the probe logs with the speed worked out from the range: [Measured]

| Clip | Frames that pass |
|---|---|
| 100%, 51%, 25%, trimmed 25% | all |
| ramp | 3 of 480 |
| reverse 50% | 0 of 239 |

A slightly wrong Speed % passes near the start of the media and fails later, so some frames would be interpolated and others not.
The message must say that the speed does not match.

### Not covered by Mode 1

- **Ramps and curves.** The position inside a ramp is unknown. The plugin outputs Resolve's frames and says so. See Mode 2.
- **Reverse.** Same idea counting down, with a start offset known to within half a frame. Phase 4.

## Mode 2: Plugin Speed (for ramps, Phase 4)

The plugin gets its own keyframeable control, so it knows the exact position at every frame. Resolve's speed tools only
set the clip's length: at a constant speed, or by trimming.

For a wanted source position `p`, with `s = floor(p)`:
`RIFE(fetch(t + s - SrcFrame), fetch(t + s + 1 - SrcFrame), p - s)`.

Fetching relative to `SrcFrame` was measured up to 8 frames away. Ramps can need far more, which must be probed first.
The exact control (speed or source frame) is a Phase 4 decision.

## Mode 3: Baked media (not planned)

A helper would write a high-frame-rate file for manual import. The gate does not need it. It stays on paper as a last resort.

## Components

```text
DaVinci Resolve process                      Separate process
+------------------------------------+       +-----------------------------+
| RifeMotionFX.ofx                   |       | rife_worker.exe             |
|  plugin   OFX entry, Inspector     |       |  RIFE engine (ncnn, Vulkan) |
|  timing   position, speed check    | ----> |  model loading              |
|  frames   fetch, convert, cache    | <---- |  CPU fallback (planned)     |
|  client   worker IPC, cancellation |       |                             |
+------------------------------------+       +-----------------------------+
             shared memory for pixels, named pipe for commands
```

| Module | Responsibility | Where | Testable without Resolve |
|---|---|---|---|
| `plugin` | OFX actions, parameters, messages, log | `src/plugin` | partly, in the mini host |
| `timing` | pure functions: position, timestep, speed check | `src/core/timing.*` | yes |
| `drawings` | held drawings and cuts | `src/core/drawings.*` | yes |
| `frames` | float RGBA to engine format and back | `src/core/frames.*` | yes |
| cache | recent results | `src/core/result_cache.*` | yes |
| `client` | start, talk to and restart the worker | `src/client` | yes, against a fake worker |
| `worker` | protocol and inference | `src/worker` | yes, against the CLI |

### How the plugin and the worker talk

- One worker serves every use of the effect in a Resolve session. It starts with the first RIFE frame and ends with Resolve, also when
  Resolve crashes. It holds about 530 MB of memory meanwhile. [Measured, outside Resolve]
- The plugin writes both pictures to shared memory and sends one request over a named pipe (`src/worker/protocol.h`). The worker
  writes the result to the same memory and answers.
- The worker exits after any error. The client then tries the frame once more with a new worker.
- Time-outs: 60 s for loading the model, 30 s for one frame. A time-out is not retried, and the worker is ended.
- After a failed start, the next attempt waits 5 s, so that a wrong model folder does not slow every frame.
- A cancelled render returns within about 50 ms. The worker finishes the frame, and its answer is thrown away.
- The model folder comes from `%LOCALAPPDATA%\RIFEMotionFX\model_folder.txt`, written by `scripts\set_model.ps1`.

### Why a separate worker process

- A GPU driver fault or an engine crash must not take down Resolve and unsaved work.
- The upstream engine can crash its process on a missing model file.
- Memory is returned to the system when the worker exits, which matters with 16 GB shared.
- The cost is small: copying a 1080p 8-bit RGB frame (about 6 MB) takes milliseconds, against 560 ms inference.

Cost: an extra executable and a small protocol. `rife-ofx` shows that in-process inference can work, so if
the worker causes trouble this decision can be reversed behind the `client` interface.

## Image handling

- Ask Resolve for CPU images: float RGBA, no tiles. Do not advertise OpenCL or CUDA support.
- Resolve and RIFE share one GPU. Vulkan and OpenCL interop is out of scope.
- **Flip vertically** before inference and back after. OFX images are bottom-up and the CLI sees top-down.
- Swap channels to BGR. The upstream code pads the right and bottom with black to a multiple of 32 and crops afterwards, as the CLI
  does. Repeating the edge instead might look better at the border; not tried.
- Alpha is interpolated linearly; RIFE handles colour only.
- First version uses 8-bit RGB for parity with the CLI. Higher precision comes later, because Resolve works in
  float and 8-bit can band in gradients.
- RIFE expects display-referred images. Values outside 0..1 are clipped, so HDR, log and linear
  timelines are unsupported at first.
- Original frames are copied through untouched, never round-tripped through 8-bit.

## Caching

1. Results: the latest RIFE frames, at most 64 MB, about ten at 1080p. Needed because Resolve asks for the same frame up to four times
   in a row. [Measured]
2. Finished effect: Resolve's clip cache does **not** work: it keeps one picture per source frame. [Measured] Render in Place works. [Measured]

A plugin disk cache is postponed until measurements show that Resolve's cache is not enough.

A result is found by a hash of its two source pictures, their size, the timestep and the model folder, not by time. A change to the
clip, an earlier effect or the preview size therefore cannot bring back a wrong frame (D-017).

## Failure behaviour

- Any failure outputs the original frame. Each different problem is reported once per session through the OFX message suite, and every
  time in the log. Resolve shows it to the user while editing. [Measured: seen by the user] During an export it has not been
  tried. [Unverified]
- GPU errors and damaged model files, which upstream ignores, are reported (D-016). The worker also checks that the engine changed the
  result picture at all.
- A "Show Problems" switch marks held, cut or failed frames so they can be inspected.
- Never blend or switch models silently.
- Check `abort()` before inference and while waiting for the worker, but do not depend on it: the probe never saw a cancel.

## Inspector feasibility

| Control | Assessment |
|---|---|
| Interpolation model | feasible |
| Speed % | feasible; Mode 1 |
| Clip frame rate | built; automatic for MP4 and MOV (0.6) |
| Keyframeable speed or source frame | feasible; Mode 2, Phase 4 |
| Automatic speed | feasible for whole percentages once the media length is known |
| Speed curves | Resolve's Retime Curves cannot be followed; keyframes in the plugin (Mode 2) |
| Smooth held drawings | built (0.5); longest hold and tolerance are fixed for now |
| Scene-cut threshold | feasible; fixed for now |
| Processing resolution | feasible; draft only, must be clearly labelled |
| GPU / CPU | feasible; CPU is about 3.5x slower at 540p |
| Interpolation multiplier, target frame rate | **not meaningful** in a filter: the timeline fixes the output rate |
| Progress display | uncertain: depends on how Resolve treats the OFX progress suite (probe) |
| Cache size and clear button | feasible |
