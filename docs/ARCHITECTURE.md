# Architecture

Status: the parts below the plugin are built and tested. **The After Effects (AE) plugin is a proposal** and depends on the probe in
[AFTER_EFFECTS.md](AFTER_EFFECTS.md). Evidence labels are defined in RESEARCH.md.

## Division of work

The layer plays at its normal speed in AE. The effect has its own **Speed %**, works out which moment of the clip belongs to each composition frame, and
draws it from the two source frames around it.

For a wanted source position `p`, with `s = floor(p)`: output frame `s` when `p` is whole, otherwise `RIFE(frame s, frame s + 1, p - s)`.

At a constant speed `p` is the time multiplied by the speed. With keyframes on the speed, it is the sum of the speed over time.

## Components

```text
After Effects process                        Separate process
+------------------------------------+       +-----------------------------+
| AE plugin (planned)                |       | rife_worker.exe             |
|  effect   controls, frames, time   |       |  RIFE engine (ncnn, Vulkan) |
|  rife     conversion, cache        | ----> |  model loading              |
|  drawings held drawings, cuts      | <---- |                             |
|  client   worker IPC, cancellation |       |                             |
+------------------------------------+       +-----------------------------+
             shared memory for pixels, named pipe for commands
```

| Module | Responsibility | Where | State |
|---|---|---|---|
| effect | AE entry point, controls, source frames, position | `src/plugin` | planned |
| `rife` | two pictures in, one picture out; worker, cache and model folder | `src/plugin/rife.*`, `paths.*` | built; takes float RGBA |
| `drawings` | held drawings and cuts | `src/core/drawings.*` | built |
| `frames` | picture format to engine format and back | `src/core/frames.*` | built |
| cache | recent results | `src/core/result_cache.*` | built; AE may make it unnecessary |
| `client` | start, talk to and restart the worker | `src/client` | built |
| `worker` | protocol and inference | `src/worker` | built |
| `retime` | source frame and fraction for a time and a constant speed | `src/core/retime.*` | built |
| `argb` | AE's pictures in 8, 16 and 32 bit to float RGBA; copying and marking | `src/core/argb.*` | built |
| probe | test effect without RIFE: source frames, marks, log | `src/plugin/ae_probe.*`, `log.*` | built; not yet run in AE |
| `frame_code` | reads frame numbers drawn into the test clip | `src/core/frame_code.*` | built; for the probe |

### How the plugin and the worker talk

- One worker serves every use of the effect in a session. It starts with the first RIFE frame and ends with the host process, also when that
  crashes. It holds about 530 MB of memory meanwhile. [Measured]
- The plugin writes both pictures to shared memory and sends one request over a named pipe (`src/worker/protocol.h`). The worker writes the
  result to the same memory and answers.
- The worker exits after any error. The client then tries the frame once more with a new worker.
- Time-outs: 60 s for loading the model, 30 s for one frame. A time-out is not retried, and the worker is ended.
- After a failed start, the next attempt waits 5 s, so that a wrong model folder does not slow every frame.
- A cancelled render returns within about 50 ms. The worker finishes the frame, and its answer is thrown away.
- The model folder comes from `%LOCALAPPDATA%\RIFEMotionFX\model_folder.txt`, written by `scripts\set_model.ps1`. `RMFX_DATA_DIR` replaces that data
  folder in tests.

### Why a separate worker process

- A GPU driver fault or an engine crash must not take down AE and unsaved work.
- The upstream engine can crash its process on a missing model file.
- Memory is returned to the system when the worker exits, which matters with 16 GB shared.
- The cost is small: copying a 1080p 8-bit RGB frame (about 6 MB) takes milliseconds, against 560 ms inference.

## Held drawings (optional)

Anime shows most drawings for two or three frames, so the movement between neighbouring frames comes in jumps. The detection joins drawings instead of
frames. It worked in the Resolve version on one anime clip (1 nearly still step in 208, against 84 without it). [Measured]

1. Compare neighbouring source frames, up to 5 before and 6 after the current one, as pictures of about 480x270. Each 16-pixel block is
   matched within 3 pixels in every direction (12 at 1080p), so a drifting camera counts little. The change is the mean of the 1% of
   blocks that differ most, because a mouth is small.
2. A change is a **held drawing** when it is tiny, or when it is less than half of the change next to it. A fixed limit cannot work: in
   one scene held frames differed by 14, in another new drawings by 4. [Measured]
3. The output lies between the start of the current drawing and the start of the next one. A longer hold than 4 frames stays still, and
   its movement takes the last 4.
4. **Cuts:** when the typical block differs by more than 28 of 255 (less in dark shots), the drawing before the cut is shown until the cut.

The decision for each frame depends only on the frames around it, so every output frame of one drawing gets the same answer.

[Measured] on 1,900 frames of a TV episode and one 96-frame clip: drawings on twos and threes were found throughout, and all 21 cuts
identified by eye, with no false one. The limits were chosen on the same material, and only one dark cut was in it. Other shows, heavy
grain and filmed footage are untested. [Unverified]

Cost: about 100 ms more per 1080p frame.

## Image handling

- RIFE takes tightly packed 8-bit BGR, top row first. Our own pictures are float RGBA, bottom row first, as OpenFX had them; `toBgr8` and `fromBgr8` flip
  and convert. A negative `rowBytes` describes pictures with the top row first.
- The upstream code pads the right and bottom with black to a multiple of 32 and crops afterwards, as the CLI does.
- Alpha is interpolated linearly; RIFE handles colour only.
- Generated frames have 8 bits per channel. Original frames must be copied through untouched.
- RIFE expects display-referred images. Values outside 0..1 are clipped, so HDR, log and linear projects are unsupported at first.

## Caching

AE keeps finished frames itself; whether it keeps every one of ours is the first thing to prove. `result_cache` holds the latest RIFE frames, at most
64 MB. They are found by a hash of the two source pictures, their size, the timestep and the model folder, not by time, so a change to the clip or an
earlier effect cannot bring back a wrong frame (D-017).

## Failure behaviour

- Any failure outputs the original frame and is reported to the user, once per problem and not for every frame.
- GPU errors and damaged model files, which upstream ignores, are reported (D-016). The client also checks that the picture was changed at all.
- Never blend or switch models silently.
- Error texts contain no private paths.
