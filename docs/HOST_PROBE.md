# Host probe (Phase 1, step 1b)

Plugin 0.2 records what Resolve gives it. It does not interpolate. Status: **built and tested outside Resolve; no
Resolve results yet.** The probe code (`src/plugin/probe.*`, `src/worker_probe`) is removed once the questions are
answered; `core/frame_code` and `tools/read_codes` stay useful for checking renders.

## Controls

| Control | Meaning |
|---|---|
| Test Brightness | 1 leaves the picture unchanged |
| Probe Reach | frames inspected before and after the current one (default 8) |
| Probe Delay (ms) | waits before returning a frame, to imitate slow inference |

Playback is slower than normal because every frame fetches 17 others by default.

## Log

`%LOCALAPPDATA%\RIFEMotionFX\probe_<date>_<time>_<process>.log`, at most 50 MB per Resolve session. It stays on this
computer and holds the clip's file name without its folder. One line per event, as `key=value` pairs:

| Event | Content | Questions |
|---|---|---|
| `host`, `suite` | host properties and available suites | P1 |
| `action` | actions received, including each `context` requested and the Resolve `page` | P2, P7 |
| `render` | one line per rendered frame | P3 to P9 |
| `helper` | result of starting a helper process and talking over a named pipe | P10 |

In a `render` line, `srcframe` is Resolve's own source frame number. `here`, `t-8` ... `t8` and `t+half` describe the
images received at the current time and at neighbouring times, as `frame/signature/id`:

- `frame`: number read from the strip in the test clip; -1 means none found, -2 means a blend of frames
- `signature`: hash of the pixels; equal values mean bit-identical images
- `id`: hash of the host's own image identifier
- `no_image` or `error` when Resolve returns nothing

`active` counts renders running at the same time; `aborted` and `delay_done_ms` show cancellation.

## Test procedure

Clip: `build\test-media\probe_24fps.mp4` from `scripts\make_test_clip.ps1`, on a 24 fps timeline, Retime Process
**Nearest**. Use a separate copy of the clip for each case, apply the effect, then render so that every frame is logged.

1. 100%
2. 50%
3. 25%
4. A speed ramp
5. Reverse
6. Trimmed by at least 20 frames at both ends
7. Case 3 on the Color page, and on the Fusion page if time allows
8. Case 3 with Probe Delay 1000 and then 3000 on a few frames; move the playhead while it waits

`tools/read_codes` lists the source frames present in a rendered file.
