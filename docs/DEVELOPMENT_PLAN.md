# Development plan

Each phase ends with a test the user can see in Resolve. Do not start a phase while the previous one fails.

## Phase 0: research. Complete

## Phase 1: minimal plugin and host probe

Toolchain: Visual Studio Build Tools 2022, installed 2027-01-01 (D-009). The OpenFX kit is already on disk. No
Vulkan SDK or model download is needed.

Step 1a, loading. Complete, checked in Resolve 21 Free on 2027-01-01:

- CMake project that builds a correct `.ofx.bundle`
- One visible control (Gain or Invert) so it is obvious that the effect runs
- Install and uninstall scripts that touch only our own bundle; administrator rights are needed
- **Done when** it appears in the Effects Library of Resolve 21.2.2 Free, its control works, and it renders

Step 1b, probing (cases 1 to 6 measured 2027-01-02, cases 7 and 8 open; results in HOST_PROBE.md). The same plugin writes a log that answers:

| # | Question | Test |
|---|---|---|
| P1 | Which host properties, contexts and suites exist? | log at load |
| P2 | Is Retimer offered? | declare it and watch for the call |
| P3 | Is `SrcFrame` supplied, and correct? | clip with burned-in frame numbers |
| P4 | Do speed changes arrive as repeats? | 100%, 50%, 25%, ramp, reverse; Nearest |
| P5 | Do fetched neighbours match the retimed stream? | fetch t-8 to t+8 and compare signatures |
| P6 | Are handles reachable? | trimmed clip, fetch beyond both edges |
| P7 | What changes on the Color and Fusion pages? | repeat P3 to P6 |
| P8 | Render threads, scales, thumbnails, cancellation | log thread, scale and abort |
| P9 | Is a slow render tolerated? | artificial 1 s and 3 s delay |
| P10 | Can a helper process start and answer? | trivial echo worker |

Test media is generated with FFmpeg and has a visible frame number on each frame.

**Gate: decided 2027-01-02.** Mode 1 at constant speed, with the position calculated from the speed (D-013). Ramps move to Mode 2 in
Phase 4. Still open: P7 (Color page), and P8 and P9 in part (cancellation, slow renders). P9 is the first task of Phase 2.

## Phase 2: RIFE integration

1. Probe a slow render and a 30 fps clip on a 24 fps timeline (HOST_PROBE.md, cases 8 and 9). Not run yet. The fake host now
   returns consecutive source frames, as Resolve does (done 2027-01-02).
2. Build the worker from upstream RIFE source and ncnn. Try current ncnn first, because it may not need the
   Vulkan SDK; otherwise ask the user before installing the SDK.
3. Check the worker against the installed CLI on the same frames with rife-v4.6. Agree a PSNR threshold
   after measuring how much the CLI varies between its own runs.
4. Connect plugin and worker; flip, pad, crop; cancellation, time-out and restart.
5. Implement Mode 1 at constant speed with the Speed % control and the `SrcFrame` check.
6. Add automatic speed for whole percentages if the media's frame count can be read reliably.

**Done when** a real clip at 25% in Resolve matches the CLI result for the same frames, by measurement and by
eye, and killing the worker mid-render does not crash Resolve.

## Phase 3: anime processing

Needs short clips chosen by the user: on twos, a hard cut, fast action, a pan behind a held character.

Grain-tolerant repeat detection, optional smoothing of held drawings, cut detection, "Show Problems", and a
model comparison. rife-v4.18 is the first candidate; downloading it needs approval.

## Phase 4: retiming controls

Ramps through Mode 2 (probe distant fetches first), reverse playback, mixed frame rates, and guidance in the plugin
when Retime Process is not set to Nearest.

## Phase 5: performance and quality

Measure first. Candidates: cache budgets, draft resolution for interactive views only, higher precision than
8-bit, newer ncnn options, and long-render stability.

## Phase 6: polish

Inspector layout, messages, installer, user guide and third-party notices.

## Postponed

Disk cache, 4K, HDR and log, test-time augmentation, baked media export, and
support for other OFX hosts.

## Testing approach

- `timing` and `frames`: unit tests without Resolve or a GPU
- `worker`: comparison against reference frames from the CLI
- Plugin: written manual checklist in Resolve, with the log attached
