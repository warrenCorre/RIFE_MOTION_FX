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

Step 1b, probing (all cases but 7 measured 2027-01-02; results in HOST_PROBE.md). The same plugin writes a log that answers:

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
Phase 4. Still open: P7 (Color page) and, from P8, cancellation.

## Phase 2: RIFE integration

1. Done 2027-01-02: probe a slow render and a 30 fps clip on a 24 fps timeline (HOST_PROBE.md, cases 8 and 9), and make the fake
   host return consecutive source frames, as Resolve does.
2. Done 2027-01-02: upstream RIFE source with current ncnn, no Vulkan SDK (D-015).
3. Done 2027-01-02 on synthetic frames: `tools/compare_rife.py`, 60 to 66 dB against the installed CLI, limit 55 dB.
   Real footage still has to be compared.
4. Done 2027-01-02 outside Resolve: the worker process, connected to the plugin, with flip, cancellation, time-out and restart (D-016).
5. Code done 2027-01-02, outside Resolve: Mode 1 at constant speed with the Speed % and Clip Frame Rate controls, the `SrcFrame` check
   and a small result cache. A 25% clip matches the CLI on all 12 frames in the mini host. Checked in Resolve the same day with a real anime clip at 25%: no failed
   frame, and equal to the CLI within the compression of the render. Still open: ending the worker during a render.
6. Started 2027-01-02: the clip's frame rate is read from MP4 and MOV files (0.6, D-019), works in Resolve on one camera clip. Still open:
   automatic speed for whole percentages, now that the frame count can be read.

**Done when** a real clip at 25% in Resolve matches the CLI result for the same frames, by measurement and by
eye, and killing the worker mid-render does not crash Resolve.

## Phase 3: anime processing

Needs short clips chosen by the user: on twos, a hard cut, fast action, a pan behind a held character.

**Started 2027-01-02, before the end of Phase 2, because the user saw dead frames.** Smooth Held Drawings with cut protection is built and
works in Resolve on one clip (0.5, D-018). Next: other shots. The rest below is open.

Grain-tolerant repeat detection, optional smoothing of held drawings, cut detection, "Show Problems", and a
model comparison. rife-v4.18 is the first candidate; downloading it needs approval.

## Phase 4: retiming controls

Ramps through Mode 2 (probe distant fetches first), reverse playback, and guidance in the plugin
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
- `client`: every failure of a worker, staged by `tests/fake_worker.cpp`
- `worker`: comparison against reference frames from the CLI, alone and through the plugin in the mini host
- Plugin: written manual checklist in Resolve, with the log attached
