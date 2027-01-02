# After Effects: feasibility and first step

Date: 2027-01-02. Evidence labels as in [RESEARCH.md](RESEARCH.md). **Chosen on 2027-01-02 (D-020). The probe is built, but
nothing here has been tried in After Effects (AE) yet.**

## Verdict

Feasible on paper, and a better fit than Resolve for this effect. One thing must be proven first: that AE renders and keeps a new picture for
every composition frame. That is where Resolve's cache failed: it kept one picture per source frame, although its frame counter said 24 fps.

## Why it fits

- An effect may ask for its own input at any time, including between frames. Footage then gives the nearest earlier frame. [Official]
- The current time is given in the layer's own time, as a fraction, not as a whole frame number. [Official]
- A Smart Render effect gets its own input with earlier effects applied. All source times must be requested in the pre-render step. [Official]
- An effect can tell AE that it uses other times, so that cached frames are dropped when those frames change. [Official]
- Cancelling and error messages are supported. [Official]
- An effect that is not marked thread-safe is called by one thread at a time. That suits one RIFE worker. [Official]

Sources: the AE C++ SDK guide at https://ae-plugins.docsforadobe.dev, pages Interaction Callback Functions, PF_InData, PF_OutData, SmartFX,
Multi-Frame Rendering and Tips & Tricks.

## Proposed design

The layer stays at 100% in AE. The effect has its own **Speed %** and asks for the frames around `time * speed`. Speed is then entered once, and keyframes
on it can make ramps by adding up the speed over time.

Do not combine it with AE's Time Stretch: the guide says that the clip's real frames can be found only without stretch or remapping, in a composition with the
clip's frame rate. [Official]

The parts that carry over are listed in [ARCHITECTURE.md](ARCHITECTURE.md). New are the AE effect itself and the conversion of its pictures, which are in alpha, red, green, blue
order. [Official]

## Open questions, in test order

1. **Does AE call the effect for every composition frame, and does a second preview show them all?** The guide says that AE reuses output "if possible", and has
   flags that influence this. It does not say what happens with a clip whose frame rate is lower than the composition's.
2. How does the slowed clip get longer than its layer? Candidates: Time Remapping switched on with its keyframes unchanged, or a precomposition. [Unverified]
3. Where does the clip's frame rate come from? AE knows it, but the guide warns effects against using such queries for rendering. Candidates: a
   setting, or reading it once and storing it in the effect.
4. Is a plugin made with SDK 26.5, which has the plug-in interface 13.29, accepted by the installed AE 26.0?
5. Memory: AE, its preview and RIFE share 15.4 GB.

New frames will take as long as in Resolve, about 0.75 s at 1080p, so a first preview runs at about 1 frame per second.

## What is needed

- **Adobe's After Effects SDK 26.5**, unpacked in `build\deps\AfterEffectsSDK`, which Git ignores. Its terms: D-021.
- After Effects 2026 (26.0) is installed, and so are Visual Studio Build Tools 2022. The guide names Visual Studio 2019 for its samples. [Measured, Official]
- Installing writes one plugin folder below AE's plug-in folder and needs administrator approval.

## First step

A probe: a small effect that asks for frames at `time * speed`, shows them, and logs each call. Use a clip with visible frame numbers.
No RIFE yet.

Exit test: at 25%, every composition frame gets its own call with the right source frames and position, and the second preview plays from AE's cache without new calls while
showing a different picture for each composition frame. Judge this by a recording of the viewer, not by a frame counter. If this fails and no flag fixes it, stop.

### The probe effect

Built on 2027-01-02 as `RIFEMotionFXProbe.aex`; in AE it is "RIFE Motion FX Probe" in the category "RIFE Motion FX". [Measured] with a fake host only, in 8, 16 and 32 bits:
right source frames, whole pictures although only a part is visible, and a cache key of its own for each composition frame.

- **Speed %** slows the clip down. **Clip Frame Rate** is needed only when the clip and the composition differ. Keyframes on the speed are not supported yet.
- It shows the source frame and asks for the next one too, as RIFE will need both. On top it draws a strip with the composition frame, and below that a bar that
  grows with the position between the two source frames. So at 25% every picture differs, and the strip can be read from a recording.
- It asks for the middle of a source frame, because rounded times could give the frame before.
- It declares `NON_PARAM_VARY` and mixes the position into AE's cache key (`GuidMixInPtr`), because its picture changes with time even where the source frame stays
  the same.
- Log: one line per pre-render and render call, with times, rectangles, scale and the frame number read from the delivered picture.

Steps in AE: import `build\test-media\probe_24fps.mp4`, put it into a 24 fps composition, apply the effect, set Speed % to 25, preview twice, and look at the log.
