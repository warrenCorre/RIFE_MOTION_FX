# Host probe (Phase 1, step 1b)

The probe records what Resolve gives the plugin. Status: **cases 1 to 6, 8 and 9 measured with plugin 0.2 in Resolve on 2027-01-02;
case 7 not run yet.** The plugin keeps the log and Probe Reach, now 0 by default: set it to 8 for case 7. Test Brightness, Probe Delay
and the helper process existed in 0.2 only; Speed %, Clip Frame Rate and the real worker replaced them. `core/frame_code` and `tools/read_codes` stay useful for
checking renders.

## Controls of plugin 0.2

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

`active` counts renders running at the same time; `aborted` and, in 0.2, `delay_done_ms` show cancellation. From 0.4, `shown` says
which picture was output: `original`, `next` (the next original), `same` (both originals are equal), `generated`, `cached`, `before_cut` (held until
another shot begins, from 0.5), `cancelled` or `failed` (with `error`). From 0.5, `from` and `to` are the two source frames the picture lies
between, counted from `srcframe`. From 0.6, `clip_fps` is the clip's rate used (0 for
the timeline's), `rate_unreadable` is 1 when Automatic could not read the file, and a `media` line gives what was read from a file. `step` is the number of source frames per timeline frame, `timestep` the position between the two originals, and
`shown_ms` the time until the picture was ready.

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
8. 100% with Probe Delay 3000 on about one second of the clip; move the playhead while it waits, then render
9. `probe_30fps.mp4` (`make_test_clip.ps1 -Fps 30`) at 50% on the 24 fps timeline

`tools/read_codes` lists the source frames present in a rendered file.

## Results, cases 1 to 3

2027-01-02, Resolve 21.2.2 Free, Edit page, 1080p24, whole media in use. All [Measured]. Case 2 ran at 51%, not 50%:
both the log and the rendered file fit 51% exactly. Retime Process was Nearest on the clips checked in the Inspector,
and no frame arrived blended.

At 25%, for the picture shown at time 59 (source frame 14):

```text
fetch time         57   58   59   60   61
source frame got   12   13   14   15   16      not 14 14 14 15 15
```

| # | Answer so far |
|---|---|
| P1 | OFX API 1.4. Contexts offered: Filter, General, Transition, Generator. CPU images up to float RGBA; no tiles. |
| P2 | Retimer is not offered. Only Filter was requested, although we declare Retimer. |
| P3 | Yes. `SrcFrame` equalled the number in the picture in all 1649 probe-clip renders checked, and equalled `floor(time * speed)`. It is a whole number. |
| P4 | Partly. The **current** picture repeats as expected. |
| P5 | **No.** Fetching `time + k` returns source frame `SrcFrame + k` at every speed: 26,384 fetches, no exception. Repeats cannot be seen in the neighbours. `time + 0.5` returns the current picture. |
| P6 | Partly. Frames after the visible end of a shortened clip are reachable. Past the ends of the media the first or last frame repeats. Trimmed starts not tested. |
| P7 | Edit page only. `ResolvePage` was absent there. |
| P8 | One render at a time, on one thread. Thumbnails arrive flagged and small (260x146, 360x203). No cancellation seen. |
| P9 | Not tested. Renders took about 0.13 s, 0.84 s at most. |
| P10 | Yes. The helper started and answered in 0.34 s. |

Further facts:

- Time does not depend on the clip's place on the timeline. It counts slowed frames from the start of the *media*; see case 6.
- The clip's frame range is the slowed length of the media: 240, 470 and 960 frames for 240 source frames at 100%, 51%
  and 25%. The unmapped range is always 0,0, so the plugin is not told the source length.
- A source frame had the same pixels whether it was the current picture or a neighbour (11,304 comparisons in one export),
  and two exports received identical pictures.
- The rendered file has 720 frames, all with the expected number.

### What this means

The two originals on either side of any output frame are directly available: times `t` and `t + 1`. What is missing is how
far between them the output frame lies. Resolve gives only the whole source frame number, and only for the frame
being rendered. Cases 4 to 6 below test ramps, reverse and trimmed clips.

## Results, cases 4 to 6

2027-01-02, same setup, one render of 1466 frames. All [Measured]. The video and the log agree on all 1466 frames, including
the 31-frame gap between two clips.

| Case | Times logged | Range | Source frames | Rule |
|---|---|---|---|---|
| 4. Ramp "Up from 0%" (10, 30, 50, 70, 90%) | 0 to 479 | 0,479 | 0 to 239 | no single speed fits; frames repeat 10 times at first, once at the end |
| 5. Reverse at 50%, first half covered by case 4 | 241 to 479 | 0,479 | 119 down to 0 | falls by 1 every 2 frames, no exception |
| 6. Media frames 31 to 209, at 25% | 124 to 839 | 0,959 | 31 to 209 | `floor(time * 0.25)`, no exception |

- **P3:** `SrcFrame` matched the number in the picture in every render, also inside the ramp and in reverse.
- **P5:** fetching `time + k` returned `SrcFrame + k` in every case (23,024 fetches). In reverse it still counts *up* the source.
- **P6, answered:** frames hidden by a trim are reachable at both ends (23 to 217 were fetched for a clip showing 31 to 209).

### What this means

- **Constant speed, trimmed or not:** position = `time * speed`. The start of the clip does not matter. Only the exact speed is
  missing. It may be worked out from the range and the media's frame count, or set by the user, and `SrcFrame` can check it:
  `floor(time * speed)` must equal it.
- **Reverse:** the same idea, counting down. Reverse has the same range as forward, so `SrcFrame` must tell them apart. The
  start offset is known only to within half a frame.
- **Ramps:** one render does not reveal the position. The whole `time -> SrcFrame` list of a clip does, but the plugin only
  sees it one rendered frame at a time.

## Results, cases 8 and 9

2027-01-02, same setup, one render of 720 frames that all have the expected number. All [Measured].

**Case 8, Probe Delay 3000, one second of a 100% clip (P8, P9):**

- Resolve waited for every frame. 99 renders took 3.0 to 3.5 s each, and the 24 exported frames are complete and in order.
- Still one render at a time, on one thread.
- `abort()` never reported a cancel, although the playhead was moved and the clip played. Whether any move fell inside a wait was not
  recorded, so do not rely on cancellation in either direction.
- Resolve asks for the same frame again, up to four times in a row with nothing changed, and renders every frame again on export.

**Case 9, 30 fps media at 50% on a 24 fps timeline:**

- Source frame = `floor(time * 0.625)` in all 562 renders, and 0.625 = 50% x 30 / 24. With 0.5 alone, 550 of them would be wrong.
- Fetching `time + k` still returns `SrcFrame + k` in the media's own frames (8,992 fetches, no exception).
- The range is 480 frames for 300 source frames, which again gives 0.625.
- The clip reports 24 fps, mapped and unmapped. The plugin is not told that the media is 30 fps.
