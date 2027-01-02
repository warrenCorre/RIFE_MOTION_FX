# Development plan

Each phase ends with a test the user can see in After Effects (AE). Do not start a phase while the previous one fails.

## Done before the move to After Effects

RIFE engine, worker, client, picture conversion, result cache, held drawings and cuts (phases 0 to 3 of the Resolve version, tag `resolve-0.6`).

## Phase 1: AE probe and gate

A small effect without RIFE, described in [AFTER_EFFECTS.md](AFTER_EFFECTS.md): it asks for source frames at `time * speed`, shows them and logs every call.

1. The user downloads the SDK; read its licence and choose the version for AE 26.0.
2. Build a minimal effect, install it, and see it change the picture.
3. Add the log and the source frames, and run the cases: 100%, 25%, 51%, a clip with a lower and a higher frame rate than the composition, keyframed
   speed, a trimmed layer, half-resolution preview, cancelling.

**Gate:** every composition frame gets its own call, and a second preview plays them all from AE's cache. Otherwise stop.

## Phase 2: RIFE in AE

Picture formats of AE, source frame pair, worker, error messages, cancelling, and the clip's frame rate.

**Done when** a real clip at 25% matches the CLI for the same frames, by measurement and by eye, the second preview is smooth in a recording of the viewer, and
ending the worker during a render does not crash AE.

## Phase 3: anime

Smooth Held Drawings in AE, then other shots: a cut, fast action, a pan behind a held character. Later "Show Problems" and a model comparison; rife-v4.18
is the first candidate, and downloading it needs approval.

## Phase 4: ramps

Keyframes on Speed %, or a source frame control, and reverse.

## Phase 5: performance and quality

Measure first. Candidates: higher precision than 8-bit, draft resolution for previews only and clearly labelled, newer ncnn options, long renders.

## Phase 6: polish

Controls, messages, installer, user guide and third-party notices.

## Postponed

4K, HDR and log, test-time augmentation, Premiere Pro.

## Testing approach

- `core` and `rife`: unit tests without a host or a GPU; `tests/fake_worker.cpp` stages every failure of a worker
- `worker`: `tools/compare_rife.py` against reference frames from the CLI
- Plugin: manual checks in AE with the log. Judge playback by the pictures in a recording, never by a frame counter.
