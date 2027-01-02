# Architecture

Status: **chosen at the Phase 1 gate on 2027-01-02 (D-013), not implemented.** Only the plugin shell and the host probe exist.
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
2. Check that `s` equals `SrcFrame`. If not, output the original frame and report it.
3. Output the original at timestep 0, otherwise `RIFE(fetch(t), fetch(t + 1), timestep)`.

The frame-rate factor is 1 for media that matches the timeline. Resolve hides the media's own rate, so the user sets it in a
**Clip frame rate** control (default: same as timeline) until it can be read from the source file (D-014).

This is correct for trimmed clips, because `t` counts from the start of the media. Each frame is computed on its own, so the
result does not depend on the order in which Resolve renders.

Frames at 100% pass through. At the end of the media both pictures are the same, and the original is output. Whether speeds
above 100% should do anything is open.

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
media's frame count, which Resolve does not supply. Reading it from the source file is planned but untested. [Unverified]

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
|  frames   fetch, convert, cache    | <---- |  CPU fallback               |
|  client   worker IPC, cancellation |       |                             |
+------------------------------------+       +-----------------------------+
             shared memory for pixels, named pipe for commands
```

| Module | Responsibility | Testable without Resolve |
|---|---|---|
| `plugin` | OFX actions, parameters, messages | no |
| `timing` | pure functions: position, timestep, speed check, holds, cuts | yes |
| `frames` | float RGBA to engine format, signatures, cache | yes |
| `client` | start, talk to and restart the worker | yes |
| `worker` | inference only | yes, against the CLI |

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
- Swap channels as needed, pad to the model's alignment by repeating edges, then crop.
- Alpha is interpolated linearly; RIFE handles colour only.
- First version uses 8-bit RGB for parity with the CLI. Higher precision comes later, because Resolve works in
  float and 8-bit can band in gradients.
- RIFE expects display-referred images. Values outside 0..1 are clipped, so HDR, log and linear
  timelines are unsupported at first.
- Original frames are copied through untouched, never round-tripped through 8-bit.

## Caching

1. Signatures: tiny, keyed by time and render scale.
2. Source frames: a few only. A 1080p float RGBA frame is 32 MB.
3. Results: small RAM cache with a fixed byte budget. Needed from the first version: Resolve asks for the same frame up to
   four times in a row. [Measured]
4. Finished effect: Resolve's own render cache, or Render in Place.

A plugin disk cache is postponed until measurements show that Resolve's cache is not enough.

Every key includes time, render scale, model and the settings that affect pixels.

## Failure behaviour

- Any failure outputs the nearest original frame and reports it once through the OFX message suite.
- A "Show Problems" switch marks held, cut or failed frames so they can be inspected.
- Never blend or switch models silently.
- Check `abort()` before inference and while waiting for the worker, but do not depend on it: the probe never saw a cancel.

## Inspector feasibility

| Control | Assessment |
|---|---|
| Interpolation model | feasible |
| Speed % | feasible; Mode 1 |
| Clip frame rate | feasible; needed when the media does not match the timeline |
| Keyframeable speed or source frame | feasible; Mode 2, Phase 4 |
| Automatic speed | feasible for whole percentages once the media length is known |
| Speed curves | Resolve's Retime Curves cannot be followed; keyframes in the plugin (Mode 2) |
| Smooth held drawings, longest hold, tolerance | feasible |
| Scene-cut threshold | feasible |
| Processing resolution | feasible; draft only, must be clearly labelled |
| GPU / CPU | feasible; CPU is about 3.5x slower at 540p |
| Interpolation multiplier, target frame rate | **not meaningful** in a filter: the timeline fixes the output rate |
| Progress display | uncertain: depends on how Resolve treats the OFX progress suite (probe) |
| Cache size and clear button | feasible |
