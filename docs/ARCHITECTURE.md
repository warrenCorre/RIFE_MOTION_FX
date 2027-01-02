# Architecture

Status: **proposed**. Nothing here is implemented. Items marked (probe) depend on Phase 1 results.
Evidence labels are defined in RESEARCH.md.

> **Probe result, 2027-01-02.** Mode 1 cannot work as written below. Neighbouring fetches return consecutive *source* frames,
> not the slowed stream, so runs of repeats cannot be found by looking around the current frame. The two originals are
> easier to get than planned; the position between them has to come from somewhere else. At constant speed it is
> `time * speed`, also for trimmed clips, so only the speed is missing. Ramps have no such rule yet. The modes will be
> revised at the Phase 1 gate. See HOST_PROBE.md.

## The central problem

An OFX filter cannot lengthen its clip, and Resolve does not appear to offer the OFX Retimer context.
So the plugin cannot simply "be Twixtor". Something else must own the clip's duration.

Resolve already does that well: Change Clip Speed, Retime Controls and Retime Curves set both the duration
and the ramp. Its weakness is only how it fills the gaps. The design is therefore:

> **Resolve owns time. The plugin owns the pixels in between.**

## Mode 1: Follow Resolve Retime (primary)

User workflow:

1. Slow the clip with Resolve's own speed tools, including ramps and curves.
2. Set Retime Process to **Nearest**, so Resolve repeats original frames instead of blending them.
3. Apply RIFE Motion FX. It replaces the repeats with generated frames.

How it works for a clip at 25% speed:

```text
Timeline time      100  101  102  103  104
Resolve supplies    A    A    A    A    B
Plugin outputs      A   .25  .50  .75   B
```

For output time `t`:

1. Find the run of identical frames containing `t`: first time `a`, first time of the next image `b`.
2. `timestep = (t - a) / (b - a)`
3. Output the original at timestep 0, otherwise `RIFE(image(a), image(b), timestep)`.

This needs no clip start position and no knowledge of the speed, which Resolve does not expose. It follows
ramps because each run has its own length. Sections at 100% or faster have no repeats and pass through.

Finding runs:

- `OfxImageEffectPropSrcFrame` gives the source frame for the current time (probe).
- Neighbouring times need an image comparison, cached as `time -> signature`.
- Same source frame means a host repeat. Different source frame with the same picture means a **held drawing**.
  Keeping these apart lets "smooth held drawings" be a separate user choice.

Known weakness: inside a ramp, run lengths are whole frames, so motion speed changes in small steps rather
than perfectly smoothly. This must be judged on real footage. Possible fix: fit a smooth curve through
neighbouring run boundaries.

Required host behaviour (probe): Edit page retiming is applied before the filter, and `fetchImage` at other
times returns the retimed stream. The frame-rate conform measurements in `rife-ofx` point that way.

## Mode 2: Plugin Speed (secondary)

The clip stays at 100% and the plugin chooses the source position from its own parameters:

- **Speed %** for constant speed
- **Source Frame**, keyframeable, for ramps

The clip's duration does not change. At 50% the clip shows the first half of its action, so the user must
extend the clip edge. That works when the clip was trimmed from longer media, and not when the media ends.

With `SrcFrame`, a keyframed absolute source frame can be resolved without the clip start:
`requestedTime = t + (targetFrame - srcFrame(t))` (probe).

## Mode 3: Baked media (fallback)

A helper reproduces the existing CLI workflow and writes a high-frame-rate file, which the user imports and
retimes in Resolve. It gives exact baseline quality and depends on no OFX temporal behaviour. Import is manual,
because scripting is a Studio feature. Build this only if Mode 1 fails its probes.

## Components

```text
DaVinci Resolve process                      Separate process
+------------------------------------+       +-----------------------------+
| RifeMotionFX.ofx                   |       | rife_worker.exe             |
|  plugin   OFX entry, Inspector     |       |  RIFE engine (ncnn, Vulkan) |
|  timing   runs, holds, timestep    | ----> |  model loading              |
|  frames   fetch, convert, cache    | <---- |  CPU fallback               |
|  client   worker IPC, cancellation |       |                             |
+------------------------------------+       +-----------------------------+
             shared memory for pixels, named pipe for commands
```

| Module | Responsibility | Testable without Resolve |
|---|---|---|
| `plugin` | OFX actions, parameters, messages | no |
| `timing` | pure functions: runs, timestep, holds, cuts | yes |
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
3. Results: small RAM cache with a fixed byte budget.
4. Finished effect: Resolve's own render cache, or Render in Place.

A plugin disk cache is postponed until measurements show that Resolve's cache is not enough.

Every key includes time, render scale, model and the settings that affect pixels.

## Failure behaviour

- Any failure outputs the nearest original frame and reports it once through the OFX message suite.
- A "Show Problems" switch marks held, cut or failed frames so they can be inspected.
- Never blend or switch models silently.
- Check `abort()` before inference and while waiting for the worker.

## Inspector feasibility

| Control | Assessment |
|---|---|
| Interpolation model | feasible |
| Mode, Speed %, Source Frame keyframes | feasible as ordinary parameters |
| Speed curves | use Resolve's Retime Curves (Mode 1); a custom graph is not planned |
| Smooth held drawings, longest hold, tolerance | feasible |
| Scene-cut threshold | feasible |
| Processing resolution | feasible; draft only, must be clearly labelled |
| GPU / CPU | feasible; CPU is about 3.5x slower at 540p |
| Interpolation multiplier, target frame rate | **not meaningful** in a filter: the timeline fixes the output rate. Mode 3 only |
| Progress display | uncertain: depends on how Resolve treats the OFX progress suite (probe) |
| Cache size and clear button | feasible |
