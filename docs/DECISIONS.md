# Decisions

Newest last. Do not rewrite history: supersede an entry with a new one.

D-001 to D-019 were made for the DaVinci Resolve version. D-020 says which of them still hold. Files they name that no longer exist are in the tag `resolve-0.6`.

## D-001: Resolve owns time, the plugin fills in frames

2027-01-01. Proposed; confirm at the Phase 1 gate.

A filter cannot change clip duration and the Retimer context appears unavailable. Resolve's speed tools already
provide duration, ramps and curves. Alternative: speed controls inside the plugin (kept as Mode 2), which leaves
the user to fix the clip's length by hand.

## D-002: Write our own plugin; do not fork rife-ofx

2027-01-01. Accepted.

It solves frame-rate conversion, and its calibration stops on repeated drawings, which is our main use case. Its
findings, and small MIT-licensed parts with attribution, remain useful.

## D-003: Run inference in a separate worker process

2027-01-01. Accepted; confirmed by probe P10 on 2027-01-02. Details in D-016.

Protects Resolve from driver and engine crashes and returns memory on exit. Costs a small protocol. Alternative:
in-process, as rife-ofx does.

## D-004: ncnn with Vulkan, CPU as fallback

2027-01-01. Accepted.

Measured working on the target GPU with FP16. CUDA is not available on this hardware.

## D-005: rife-v4.6 is the reference model

2027-01-01. Proposed; the user must confirm it produced the results they liked.

It is the model in the user's CLI script, supports arbitrary timesteps, and was the fastest tested. rife-anime
is rejected for retiming: midpoint only, and about three times slower here.

## D-006: No dependency on Resolve scripting

2027-01-01. Accepted.

Blackmagic lists the Scripting API as Studio-only from 21.1, and the target is Free.

## D-007: Use the OpenFX kit installed with Resolve

2027-01-01. Accepted.

It matches the host version and includes Blackmagic's private properties. Phase 1 copies the needed BSD-licensed
files into `third_party/` so that a Resolve update cannot break the build.

## D-008: Do not copy Gyroflow code

2027-01-01. Accepted.

GPL-3.0. It is used only as evidence of host behaviour.

## D-009: Build with Visual Studio Build Tools 2022

2027-01-01. Accepted; the user approved the install.

MSVC v143 is widely used by the libraries we expect to need, such as ncnn. Only the compiler, Windows SDK and CMake
tools were selected. Alternative: the newer Visual Studio release, with less proven library support.

## D-010: Use the OpenFX kit in place; do not copy it

2027-01-01. Accepted. Supersedes the copying part of D-007.

This repository is public, and two kit headers (`ofxImageEffectExt.h`, `ofxParamExt.h`) carry no licence notice. CMake
reads the kit from the Resolve installation and warns if its date differs from the tested one. Cost: building needs
Resolve installed, and a Resolve update can change the kit.

## D-011: Test the built plugin in a small fake host

2027-01-01. Accepted.

`tests/mini_host.cpp` drives the real plugin file through load, describe, create, render and unload. It catches
crashes and wrong pixels quickly, and can later simulate repeated frames. It does not replace checks in Resolve.

## D-012: Read Resolve's raw arguments in our own entry point

2027-01-01. Accepted.

Resolve's source frame number and current page arrive only as raw action arguments, and the kit's C++ wrapper drops
them. The plugin factory returns its own entry point, which notes the arguments and calls the wrapper's. This needs no
change to the kit, and Phase 2 can use it to read the source frame.

## D-013: Phase 1 gate: Mode 1 at constant speed, with the position calculated

2027-01-02. Accepted. Confirms D-001 and, through probe P10, D-003.

**Chosen:** Mode 1, changed. The plugin no longer looks for runs of repeated frames. It calculates `position = time * speed`, takes
the two source frames from the current and next fetch, and checks itself against `SrcFrame`. The speed comes from a Speed %
control first; automatic speed follows once the media length can be read.

**Why:** the probe showed that neighbouring fetches return consecutive source frames, so runs cannot be seen, while the rule
above fitted every forward constant-speed frame measured, trimmed or not. Mode 1 keeps Resolve in charge of the clip's length.

**Cost:** Resolve's ramps and curves, a main reason for D-001, cannot be followed. Ramps move to Mode 2 in Phase 4, with
keyframes in the plugin. The user enters the speed twice, and must update Speed % after changing the clip's speed.

**Alternatives:**

- Mode 2 first: covers ramps, but needs fetches far from the current frame, which are not measured, and more controls.
- Remembering `SrcFrame` from earlier renders to rebuild a ramp: results would depend on render order, and Resolve could cache
  the wrong ones.
- Estimating the speed from `SrcFrame` alone: imprecise near the start of the media.

**Affected:** `timing` gets simpler. Nothing already built changes, except that the slowed clip in `tests/mini_host.cpp` imitated the
old assumption. It was corrected on the same day.

## D-014: Include the media's frame rate in the position

2027-01-02. Accepted. Extends D-013.

A 30 fps clip on a 24 fps timeline advances by `speed * 30 / 24` source frames per output frame, and Resolve reports 24 fps for it.
Speed % alone would fail the `SrcFrame` check on nearly every frame. The plugin gets a Clip frame rate control, defaulting to the
timeline's rate. Reading the rate from the source file comes later, with automatic speed. Alternative: one combined
"source frames per output frame" value, which needs no second control but is hard for a user to work out.

## D-015: Build RIFE from pinned sources, outside the repository

2027-01-02. Accepted. Follows D-004.

`scripts/get_deps.ps1` fetches ncnn `20261020` (checksum checked) and rife-ncnn-vulkan `a7532fc` into `build/deps`, which Git ignores,
and builds ncnn. Neither is copied into this repository. One line of upstream's `warp.cpp` is switched off in a generated copy,
because current ncnn has removed 8-wide GPU data. OpenMP is off, so the program needs no extra runtime DLL.

The engine builds in Release only: ncnn is large, and a Debug build cannot link the Release runtime. Our limit for agreement with
the installed CLI is 55 dB, below the 60 dB measured and far above any visible difference.

Alternatives: the 2022 ncnn that upstream pins, which needs the Vulkan SDK; starting the CLI for each frame, which would reload
the model and pass pictures through files.

## D-016: Worker protocol, and errors that upstream ignores

2027-01-02. Accepted. Completes D-003.

**Chosen:** one request and one answer per frame over a named pipe, pictures in shared memory, and a worker that exits after any
error. Restarting is the only recovery, so there is one path to test. The pieces are described in ARCHITECTURE.md.

**Changes to upstream:** our generated copy of `rife.cpp` also checks the results of loading the model, running the network and waiting
for the GPU. Without this, a model file cut in half gave a false picture that counted as a success. [Measured] The downloaded sources
stay unchanged, and the output is the same as before.

**Model folder:** a one-line settings file, not an Inspector control. It is the same for every clip, and a path saved in each Resolve
project would break when the folder moves.

**Alternatives:** inherited handles instead of names, with less to clash but harder to test by hand; keeping the worker after an
error, which is not safe after the GPU has been lost.

## D-017: Find cached frames by the contents of their source pictures

2027-01-02. Accepted. Replaces the plan to use time and render scale as the key.

The plugin is not told when something before it changes, such as another effect or the clip's trim. A key made from time could then
return an old picture. Hashing both pictures costs a few milliseconds and cannot go stale. Cost: the two pictures must be fetched and
converted even when the result is known, about 30 ms at 1080p, against 700 ms for a new frame.

## D-018: Recognise held drawings by comparing each change with its neighbours

2027-01-02. Accepted.

**Why:** the first real render matched the CLI, but 23 of 53 source steps had no movement and the user saw dead frames. A fixed limit
failed on real anime: noise and camera moves change held frames more in one scene than a new drawing does in another.

Each change is measured after allowing for a small shift, then compared with the changes next to it. See "Held drawings" in
ARCHITECTURE.md. The movement is limited to 4 source frames, so a long still moment stays still.

Off by default, because it changes the animator's timing. Cut protection belongs to the same switch, so that the plugin without it stays
identical to the CLI.

## D-019: Read the clip's frame rate from its file with our own small reader

2027-01-02. Accepted. Completes D-014.

**Why:** the user's first camera clip runs at 28 fps, which the list did not offer, so no frame was interpolated. Nobody should have to
look up a clip's frame rate.

**Chosen:** about 100 lines that read the index of MP4 and MOV files. On the user's own files the frame count and average rate agree with
ffprobe for all 198 that it could read. Cut or damaged files are refused; the tests cut a file at every byte and change every byte.

**Alternatives:** Windows Media Foundation, which knows more formats but loads third-party code into Resolve and does not show whether
a clip is uneven; FFmpeg, a large dependency; starting ffprobe, which may not be installed.

**Uneven clips:** the file alone does not tell whether Resolve uses a round rate or the average. The slowed length that Resolve reports does.
One such clip has been measured.

**Saved projects:** Automatic is a new entry at the end of the list and the new default. The old entries keep their meaning, so an effect
saved with "Same as timeline" behaves as before.

## D-020: Move to After Effects and remove the Resolve version

2027-01-02. Accepted; the user's choice.

**Why:** Resolve's clip cache keeps one picture per source frame, so cached slow motion plays as choppily as without RIFE, and only Render in Place, which makes a new
file, plays smoothly. [Measured] The user edits more comfortably in After Effects and is uninstalling Resolve. Without Resolve the OpenFX kit is gone too, so the old plugin could no
longer be built.

**Removed:** the OFX plugin, its probe and log, the fake OFX host, the position check against Resolve's source frame, the MP4/MOV frame rate reader, the installer and
the probe results. **Recoverable** from the tag `resolve-0.6`.

**Kept:** engine, worker, client, conversion, cache and held drawings. The checks of these that ran inside the fake host are now in `tests/test_rife.cpp`, and
`tools/slow_frames.cpp` takes its place in the comparison with the CLI.

**Still valid:** D-002 (without its OFX part), D-003, D-004, D-005, D-008, D-009, D-015 to D-018. **No longer:** D-001, D-006, D-007, D-010 to D-014, D-019.

**Risk:** nothing has been tried in After Effects yet. If its cache drops frames as well, the probe shows it before more is built.

**Alternatives:** keep both versions, which doubles the work and cannot be tested without Resolve; a new repository, which would lose the history of the shared parts.

## D-021: Use Adobe's SDK 26.5 and keep it out of the repository

2027-01-02. Accepted. The zip holds no licence file, and its source files refer to Adobe's licence agreement. The Adobe Developer Terms of Use (last updated
June 18, 2024) cover SDKs. [Official]

- Section 4.1 allows using the SDK to develop and test our own plug-ins, and passing on parts of it only inside an approved plug-in in compiled form. So no header, sample or
  tool of Adobe goes into this public repository, and we do not copy sample code. Our own source may name the headers it needs.
- Section 5 lets Adobe require approval before a plug-in is distributed. Read it again before giving the compiled plug-in to anyone else.
- Section 6.6 forbids combining the SDK with software whose licence would force the SDK open, such as the GPL. Another reason against GPL code.
- Section 6.16 forbids using Adobe's software or its output to train AI models. We only run a finished model.

This is our reading, not legal advice.

`PiPLtool.exe` from the SDK runs during the build. It cannot open paths with spaces, so CMake calls it with bare file names.
