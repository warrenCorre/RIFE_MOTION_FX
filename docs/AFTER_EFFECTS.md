# After Effects: feasibility

Date: 2027-01-02. Evidence labels as in [RESEARCH.md](RESEARCH.md). **Nothing is built.** No SDK was downloaded, and nothing here has been tried in
After Effects (AE).

## Verdict

Feasible on paper, and a better fit than Resolve for this effect. One thing must be proven first: that AE renders and keeps a new picture for
every composition frame. That is where Resolve's cache failed.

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
on it can make ramps by adding up the speed over time. Resolve could do this only as Mode 2.

Do not combine it with AE's Time Stretch: the guide says that the clip's real frames can be found only without stretch or remapping, in a composition with the
clip's frame rate. [Official]

| Part | Lines | For AE |
|---|---|---|
| worker, worker client | 594 | unchanged |
| timing, held drawings, hash cache, MP4/MOV reader, frame codes | 627 | nearly unchanged |
| picture conversion | 125 | new version: AE uses alpha, red, green, blue order |
| RIFE glue, model path, media path | 248 | small changes |
| OFX plugin and probe | 710 | replaced by an AE plugin |

## Open questions, in test order

1. **Does AE call the effect for every composition frame, and does a second preview show them all?** The guide says that AE reuses output "if possible", and has
   flags that influence this. It does not say what happens with a clip whose frame rate is lower than the composition's.
2. How does the slowed clip get longer than its layer? Candidates: Time Remapping switched on with its keyframes unchanged, or a precomposition. [Unverified]
3. Where does the clip's frame rate come from? AE knows it, but the guide warns effects against using such queries for rendering. Candidates: a
   setting, or reading it once and storing it in the effect.
4. Is a plugin made with the current SDK accepted by AE 26.0? The 27.0 SDK exists. The guide advises the latest headers and testing in each version.
5. Memory: AE, its preview and RIFE share 15.4 GB.

New frames will take as long as in Resolve, about 0.75 s at 1080p, so a first preview runs at about 1 frame per second.

## What is needed

- **Adobe's After Effects SDK.** The download page asks for an Adobe sign-in [Measured], which the user must do. Size and licence were not visible before sign-in.
  Read the licence before use. Keep SDK files out of this public repository; forum users report that it forbids sharing them. [Reported]
- After Effects 2026 (26.0) is installed, and so are Visual Studio Build Tools 2022. The guide names Visual Studio 2019 for its samples. [Measured, Official]
- Installing writes one plugin folder below AE's plug-in folder and needs administrator approval.

## First step, if accepted

A probe like the one for Resolve: a small effect that asks for frames at `time * speed`, shows them, and logs each call. Use a clip with visible frame numbers.
No RIFE yet.

Exit test: at 25%, every composition frame gets its own call with the right source frames and position, and the second preview plays from AE's cache without new calls while
showing a different picture for each composition frame. If this fails and no flag fixes it, stop.
