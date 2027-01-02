# Session state

Last updated: 2027-01-02

| | |
|---|---|
| Stage | Phase 3 started: Smooth Held Drawings works in Resolve on one clip. Phase 2 open: ending the worker during a render, step 6 (frame rate built, speed open) |
| Source code | plugin 0.6: RIFE slow motion at one constant speed (Mode 1), clip frame rate read from the file, optional smoothing of held drawings |
| Build status | Release and Debug build cleanly; 8 of 8 tests pass in both |
| Working features | in Resolve 21 Free, one anime clip at 25%: RIFE slow motion (0.4) and Smooth Held Drawings (0.5) |
| Installed version | 0.6 with rife-v4.6, installed 2027-01-02, works in Resolve on one camera clip |
| Known bugs | **Resolve's render cache keeps one picture per source frame, so cached playback is as choppy as without RIFE** (exports are not affected; Render in Place solves it); In 0.5: no way to enter a phone's 28 fps, and "%" in a message can arrive garbled (both fixed in 0.6). RIFE smears the largest drawing changes (see the last tests) |
| Current commit | run `git log -1` |

## Completed

- Machine, tools, GPU and Resolve installation inspected
- OpenFX kit, Resolve manual and three existing OFX plugins studied
- RIFE benchmarked on the target GPU and CPU with synthetic frames
- Phase 0 documents written
- Repository published at https://github.com/warrenCorre/RIFE_MOTION_FX (public)
- Visual Studio Build Tools 2022 installed and tested
- Step 1a code: CMake project, plugin, unit test, mini host test, build, install and test-clip scripts
- Step 1a check in Resolve: installed, applied, adjusted and rendered by the user
- Step 1b probe, readable test clip and `read_codes` tool (HOST_PROBE.md)
- Step 1b cases 1 to 3 (100%, 51%, 25%) rendered by the user and analysed
- Step 1b cases 4 to 6 (ramp, reverse, trimmed) rendered and analysed
- Phase 1 gate: Mode 1 at constant speed, position calculated from the speed (D-013)
- Fake host corrected to return consecutive source frames, as Resolve does; 3 of 3 tests pass in Release and Debug
- Step 1b cases 8 and 9 (3 s per frame, 30 fps media) rendered by the user and analysed (D-014)
- RIFE engine (`src/worker/engine.*`) built with current ncnn without the Vulkan SDK (D-015)
- `tools/rife_frames.cpp` and `tools/compare_rife.py`: our engine matches the installed CLI
- Worker process, client, picture conversion and their tests; connected to the plugin (D-016)
- Mode 1: position from Speed % and Clip Frame Rate, `SrcFrame` check, result cache (D-017)
- Smooth Held Drawings: held drawings and cuts found by comparing source frames (D-018)
- Clip Frame Rate on Automatic, read from MP4 and MOV files, and Other to type a rate (D-019)

## Current architecture

Resolve's Change Clip Speed sets the length. The plugin (`src/plugin`) calculates each frame's position from Speed % (`src/core/timing.*`),
converts the two source frames around it (`src/core/frames.*`) and sends them through a client (`src/client`) to a worker process
(`src/worker`) that runs RIFE. See ARCHITECTURE.md.

## Dependencies

- Present: Git, Python, FFmpeg, Resolve 21.2.2 Free, OpenFX kit, rife-ncnn-vulkan CLI with models
- Visual Studio Build Tools 2022 17.14.47: MSVC 19.44 (v143), Windows SDK 10.0.26100, CMake 3.31.6, Ninja 1.12.1.
  Not on PATH; first run
  `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`
- `build/deps` (ignored by Git): ncnn 20261020 and rife-ncnn-vulkan a7532fc, from `scripts/get_deps.ps1`. No Vulkan SDK needed.

## Last successful tests

2027-01-02, plugin 0.6 in Resolve 21 Free, the 28 fps phone clip at Speed % 25, Clip Frame Rate on Automatic, 24 fps timeline: [Measured]

- The frame rate was read from the file inside Resolve (28 fps, 7 ms). All 252 frames of the clip: 241 RIFE frames, 11 originals, no failure,
  median 0.75 s per new frame.
- **Resolve's render cache does not work for this effect.** (An earlier version of this note said it did, from Resolve's frame counter alone.)
  Filling it rendered all 252 frames in 199 s and turned the bar blue. Playback then runs at 24 fps by the counter, but a recording of
  the viewer shows only 7 picture changes per second. Compared with an export, each picture shown is the RIFE frame for the *last* timeline
  frame of its source frame (positions 28.88, 29.75, 30.92, 31.79 ...). So the cache holds one picture per source frame, and later frames
  replace earlier ones.
- Without the cache, a run of 40 renders took 33 s, about 1.2 per second.
- **Render in Place works.** On a copy of the timeline it took 3.5 minutes for the 10.5 s clip (242 RIFE frames, 10 originals, no failure) and made a
  146 MB ProRes 422 file. Each of its 252 frames matches the same frame of the 0.5 export best, and no neighbours are equal. A recording of the
  viewer shows 24 picture changes in every second, 50 ms apart at most, and 251 different frames; the first was already on screen.
- 0.5 with the workaround Speed % 29.17: the user's export has 252 RIFE frames and no failure, and no two neighbouring frames are equal.
- Not checked: an export with 0.6 from the Deliver page, and the new frames by eye at full size.

2027-01-02, plugin 0.6, outside Resolve: [Measured]

- The frame rate reader agrees with ffprobe on frame count and average rate for all 198 of the user's MP4 and MOV videos it read, in 8 ms
  at most. It did not read 3 MKV, 1 WebM, and 15 files without a normal frame table (14 of them hold a single frame).
- The 28 fps phone clip gives 257 frames and 28.0099 fps on average. Resolve's slowed length of 881 frames fits 28 (881.1) and not the average
  (880.8). With 28, all 253 positions in the 0.5 log pass the check at Speed % 25; with 23.976, all 217 of the anime clip.
- Mini host: a 257-frame clip with the same timing renders at 25% without a failed frame, from a file with non-English letters in its name.
- `compare_rife.py` passes as before, 60.9 dB at worst.
- Found by the tests: the message text is a printf format, so "Speed % does" came out as "Speed  224oes". Percent signs are now escaped and the
  message no longer needs one. The garbling was seen in the mini host; what Resolve showed was not recorded.

2027-01-02, plugin 0.5 in Resolve 21 Free, a 28 fps 4K phone clip at 25% on a 24 fps 1080p timeline, rendered by the user: [Measured]

- **No frame was interpolated.** Clip Frame Rate was "Same as timeline", so every position failed the check and the originals were shown.
  The log's 253 positions all fit 25% x 28 / 24 = 0.29167, and the file says 28 fps. The list does not offer 28.
- Workaround without a new version: Speed % 29.17 with "Same as timeline" passes the check at all 253 positions (calculated from the log,
  not yet rendered in Resolve).
- The same clip, scaled to 1080p, in the mini host at 25% with real RIFE, 15 source frames: 42 new frames, no failure, 0.75 s each. In the 9
  frames viewed, face, clothes and background are clean; a finger on a fast-moving hand breaks up.
- Resolve gave the source file name when it created every effect that stayed on a clip, in both logs of 0.4 and 0.5 and the probe's. Only short-lived
  instances, seen while dragging the effect, had none. So reading the rate from the file looks possible (untested).

2027-01-02, plugin 0.5 in Resolve 21 Free, Smooth Held Drawings on, the same anime clip at 25%, rendered by the user to H.264: [Measured]

- Export of 209 frames: 186 RIFE frames, 23 originals, no failure. 170 s in all, 0.82 s per output frame; median 0.77 s per new frame.
- Nearly still steps: 1 of 208, against 84 of 208 in the 0.4 render.
- On 60 frames in the middle, the plugin in the mini host uses the same source frames and positions, and the pictures agree to 45.6 to
  48.2 dB, so what is left is the H.264 compression. `srcframe` is one lower in Resolve at some whole positions and `from`/`to` shift with it;
  compare `srcframe + from` and `srcframe + to`, not `from` and `to` alone.
- By eye, in the frames viewed: lines stay sharp, but the largest mouth changes smear for a few frames (around output frames 160 and 207).
  The last frame of the export lies in the middle of such a change and is clearly smeared.
- Before Speed % was 25, 195 preview renders showed originals with the mismatch message, as intended.

2027-01-02, plugin 0.5 in the mini host with real RIFE, 36 frames of the same anime clip at 25%, Smooth Held Drawings on: [Measured]

- In 132 output frames, 38 steps were nearly still in the 0.4 render and none now. No failures. By eye: lines stay sharp, but at the
  largest jump (a mouth from nearly closed to wide open) the lower lip and teeth smudge for about 3 frames.
- About 0.80 s per new 1080p frame, against 0.70 s without the switch. With the switch off, the CLI comparison gives the same results as 0.4.

2027-01-02, plugin 0.4 in Resolve 21 Free, a real anime clip at 25%, rendered by the user to H.264: [Measured]

- 213 of 213 frames right: 159 RIFE frames, 54 originals, no failure. Median 0.67 s per new frame, 0.86 s at most, next to Resolve.
- On a 48-frame fast part, RIFE frames agree with the installed CLI to 45.5 to 47.7 dB and originals with the source to 46.2 to 48.2 dB. So
  what is left is the H.264 compression.
- **The user still sees dead frames.** The clip holds most drawings for 2 or 3 frames: 23 of the 53 source steps used have no movement.
  At 25% a drawing held for 3 frames stands nearly still for 8 output frames and then moves during 4. Smoothing this is the Phase 3 task.
- The media is 23.976 fps on a 24 fps timeline. See TECHNICAL_LIMITATIONS.md.
- Speed % was first set to 25 on a clip that was not slowed: 167 renders showed originals, as intended, and Resolve showed the
  plugin's message (seen by the user; exact look not recorded).

2027-01-02, plugin 0.4 in the mini host with real RIFE: a 3-frame clip slowed to 25% matches the installed CLI on all 12 frames, at 1080p and
1000x562. Originals and the end of the clip are exact, RIFE frames agree to 60.9 dB or better. About 0.72 s per new 1080p frame.

2027-01-02, the position rule run on 3,345 real renders in the 0.2 probe log: every frame passes at 100%, 51%, 25%, trimmed 25% and 30 fps
media at 50%. A ramp fails on 476 of 493 renders and a reversed clip on all 250, as intended. 6 more planted bugs are all caught.

2027-01-02, plugin 0.3 in the mini host with real RIFE, rife-v4.6, 1080p and 1000x562: the plugin gives exactly the bytes of the engine, and
12 frames agree with the installed CLI to 60.9 dB or better. About 0.82 s per 1080p frame through the plugin, against 0.77 s for the engine
alone at the time. The worker used about 530 MB.

2027-01-02, real worker, same setup: killed three times during a render, all 6 frames still came out identical; host killed while the worker was
busy, no worker left 0.7 s later; model files cut in half are refused with a message. 7 bugs planted on purpose are all caught by the tests.

2027-01-02, `compare_rife.py`: 12 generated frames at 1080p and 1000x562, rife-v4.6, 60.9 to 65.7 dB against the installed CLI.
Synthetic frames only. About 0.65 s per 1080p frame on battery, the same as the CLI. The first model load took 7.3 s, a later one 1 s.

2027-01-02, probe 0.2 in Resolve 21 Free: 3-second frames are tolerated and exported correctly; 30 fps media on a 24 fps timeline follows
`time * speed * 30 / 24`. All 720 frames of the render are as expected.

2027-01-02, probe 0.2 in Resolve 21 Free: a 1466-frame render of a ramp, a reversed clip and a trimmed clip agrees with the log
on every frame. At constant speed the source position is `time * speed`, also when trimmed.

2027-01-02, probe 0.2 in Resolve 21 Free: a 720-frame render of three clips has the expected source frame in every position.
`SrcFrame` is correct at each speed; neighbouring fetches return consecutive source frames; Retimer is not offered; the
helper process works from inside Resolve.

2027-01-01, probe 0.2 in the mini host, Release and Debug: a simulated 25% clip is logged with the right frame numbers
before, at and after the current time; cancelling stops the delay; the helper process answers and exits.

2027-01-01: `read_codes` read all 240 frames of the probe clip correctly at 1080p and 480x270, and marked a blend of two
frames as a blend.

2027-01-01, in Resolve 21 Free: the effect is listed under Open FX and its slider changes the viewer picture. A render
of the 240-frame test clip at Test Brightness 3.132 has 240 frames and no visible watermark in the frames viewed
(0, 100 and 239). Their grey background went from 64 to 200, as expected (64 x 3.132 = 200.4).
Finding: the Effects search covers only the selected section, so select Open FX before searching.
Finding: Resolve adds its own "Use Alpha" checkbox below our controls.

2027-01-01: `scripts\build.ps1`, Release and Debug. The plugin loads in the mini host, describes itself, reports
identity at brightness 1, renders correct pixels at 2, and returns errors for a missing or wrong-format source.

2027-01-01: a throwaway x64 C++17 DLL that includes the kit's `ofxCore.h` built with CMake and Ninja at `/W4 /WX`
and loaded from Python. This proves the toolchain only, not a plugin.

2027-01-01: the installed CLI with rife-v4.6 at 540p, 720p and 1080p on the GPU. About 0.56 s per generated
1080p frame.

## Waiting on the user

1. Confirmation that rife-v4.6 through `RIFE.cmd` is the quality baseline (Flowframes used rife-v3.1)
2. Later, for Phase 3: a few short anime clips

## Exact next task

**Undecided: After Effects or Resolve.** The user misses AE's playback and asked what an AE version needs. The answer is in
[AFTER_EFFECTS.md](AFTER_EFFECTS.md): feasible on paper, nothing built. If they choose it, start with the probe described there; the user must sign in at
Adobe to get the SDK. If they stay with Resolve, first try to declare the output as frame-varying (`getClipPreferences`, `setOutputFrameVarying`), which may make
Resolve's cache keep every frame. Untested.

For Resolve:

0.6 works on the camera clip (see the last tests). For smooth playback
in the timeline, use Render in Place; Resolve's clip cache cannot hold the new frames. Possible later, if the extra step is a nuisance:

- A compound clip around the slowed clip. Untested; the inner clip's cache may get in the way.
- A larger cache in the plugin (memory or disk) with Render Cache off. A cached 1080p frame takes about 30 ms now, out of 42 ms at 24 fps,
  so this needs a faster lookup.

Exports must not use "Use render cached images" (Deliver, Advanced Settings): they would probably get the same wrong pictures. [Unverified]

After that, other anime shots: a cut, fast action, a pan behind a held character. The user has a before/after video
(`build/demo/before_after.mp4`, not in Git).

Then, in this order unless the user says otherwise: end
`rife_worker.exe` during a render in Resolve; the rest of step 6, automatic speed.

The model is read from the user's rife-v4.6 folder for now. Case 7 (Color page) is open and does not block Phase 2.
