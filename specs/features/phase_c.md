# Phase C: Separation spike and synthetic-reference scoring

Status: implementation in progress. User authorized proceeding while deferring the Phase B latency measurement.

Covers steps 5 and 6 of [development_plan.md](../development_plan.md), using [requirements.md](../requirements/requirements.md) as reference. Result: a go/no-go on CPU vocal separation, and a playable demo where you sing a scale or melody against an audible reference and get a score. No song import, library or session state machine.

## Prerequisite

The [Phase B](phase_b.md) POC gate is reported as passed, but [phase_b_latency.md](phase_b_latency.md) has no complete device-backed measurement. The user explicitly chose to defer C0 and continue implementation. The gate remains **unverified**, and no latency acceptance is implied. Revisit the measurement before claiming Phase B latency acceptance; the implementation may proceed meanwhile.

## Decisions

From user:

- Points are awarded per note. Timing is in-tune presence plus a forgiving onset bonus.
- One configurable pitch tolerance, default ±100 cents. No penalty for singing during reference silence.
- Score is a 0-100 percentage over the notes finished so far.
- Note score is 80% in-tune time and 20% onset bonus (full within ±150 ms, zero at 400 ms), weighted by note length. All values configurable.
- References: built-in scales and melody, plus bounded Standard MIDI Files split into selectable non-drum channel parts. Of overlapping notes within a part, keep the loudest (higher pitch breaks equal-velocity ties). The implementation uses a small in-project parser rather than introducing an uninitialized TinyMidiLoader submodule.
- The reference is audible, with a mute toggle.
- Controls: Start, Pause, Resume (2 s rewind, finished notes stay scored), Stop, Restart, with a count-in.
- Latency is compensated automatically from the loopback result, plus a manual offset slider.
- Hit/miss: note bars fill green where in tune, the trail is coloured, and a widget shows the percentage.
- Spike compares htdemucs v4, MDX-Net and Spleeter. Python is allowed, but final timing is measured with C++ ONNX Runtime. It lives in `spikes/separation/`.
- Separation tiers for a 4-minute song: fast under 2 min, balanced under 5, quality under 10. Go if balanced is met; the others are optional.
- Spike test audio: user-supplied songs and freely licensed multitracks.

Planner defaults (not yet confirmed):

- "Single-track MIDI" means exactly one non-drum channel with notes. A separate tempo track is fine.
- Of equally loud overlapping notes, keep the higher one.
- Segmentation splits on silence over 100 ms, or a pitch change over 0.8 semitone lasting 60 ms. Notes under 100 ms are dropped.
- Count-in is 3 clicks, one second apart. Resume uses only the 2 s rewind.
- Without a loopback result, latency is estimated from the audio period sizes, with a warning.
- Scoring uses the same 0.45 confidence threshold as the Pitch Lane.
- Peak RAM limit for separation is 8 GB.

## Steps

### C0. Latency record (deferred by user)

1. The user chose to defer the manual gate in [phase_b_latency.md](phase_b_latency.md). Its status remains unverified; this is not a pass.

### S. Separation spike (parallel with B1-B4)

Throwaway code in `spikes/separation/`, outside the main CMake build. Scripts and the report are committed; models, audio, stems and the venv are ignored by git.

2. Python venv (torch, onnx, onnxruntime) for export and comparison. Download models from official sources only; record versions, URLs and SHA-256.
3. For htdemucs v4, MDX-Net vocal model(s) and Spleeter, check ONNX export feasibility and note any STFT or chunking that C++ would have to reimplement.
4. Collect 2-3 user songs and freely licensed multitracks with true vocal stems.
5. C++ harness with a pinned ONNX Runtime release on the Ryzen 7 PRO 5850U: wall time, peak RSS and thread count for each viable model. Final numbers come only from this harness.
6. Compare quality by listening, SDR on the multitracks, and agreement between `YinDetector` contours of the estimated and true vocal stems.
7. Write `spikes/separation/REPORT.md`: model per tier, timings, RAM, quality and go/no-go. Go requires the balanced tier to be met with quality the user accepts by listening. On no-go, list alternatives and ask the user.

### B1. Core types

8. `Note` (start, duration, `Pitch`) and `ReferenceTrack` (title, ordered non-overlapping notes) in `core`.

### B2. Scoring (after B1)

9. `IScoringStrategy`: load a reference, consume `PitchFrame`s stamped in song time, advance to a song time, emit a `ScoreEvent` per finished note, expose the running total, reset.
10. Default per-note strategy with `ScoringConfig` (`tolerance_cents` 100, `confidence_threshold` 0.45, `presence_weight` 0.8, `onset_weight` 0.2, `onset_full_ms` 150, `onset_zero_ms` 400):
    - Pitch distance is circular over 12 semitones (octave-invariant).
    - Presence is in-tune voiced time divided by note duration.
    - Onset bonus depends on the offset of the first in-tune frame from the note start: full up to `onset_full_ms`, linear to 0 at `onset_zero_ms`.
    - Total is the duration-weighted mean over finished notes, 0-100.
    - Frames at or before the latest consumed song time are ignored, so a resume rewind cannot count twice or change finished notes.
11. Segmentation function from a contour to notes, using the planner defaults. Real songs use it from development plan step 8.
12. Built-in scales and a short melody. Bounded Standard MIDI File loader; splits non-drum channels into separate selectable parts and rejects empty, corrupt, and oversized files with a clear message.
13. `tests/scoring/`: exact, octave, semitone and out-of-tolerance; unvoiced and low confidence; singing in silence; early and late onset; weighting; rewind; reset; config changes; segmentation; good and bad MIDI files.

### B3. Audio: transport and reference tone (after B1; C0 deferred)

14. `AudioCallbackProcessor`: realtime-safe reference synth (track swapped only while stopped), count-in clicks, mute and volume, stopped/count-in/playing/paused states, atomic transport position. Resume rewinds 2 s. `AudioEngine::song_position_seconds()` returns the transport position.
15. Timeline alignment. `PitchTracker` timestamps count from its own start, so the processor exposes the transport anchor in the same capture-sample base. Reset both together on start and reconfigure, and account for dropped samples.

    `song time = (frame.t - anchor) - round trip - half analysis window - manual offset`

16. `tests/audio/`: synth output, count-in, pause and resume rewind, mute, anchor mapping including a tracker reconfigure.

### B4. UI and wiring (after B2 and B3)

17. Scoring view model and commands in `ui_widgets`, which still depends only on `core`.
18. Widgets:
    - Reference and transport: built-in picker, MIDI path, transport buttons, mute, tolerance, latency offset slider showing the automatic value.
    - Live score: percentage, and the final value at the end.
19. `PitchLaneWidget`: the now line is the song time; draw reference bars in both orientations, folded and unwrapped; fill bars green where in tune; draw the trail at compensated time in hit/miss colours.
20. `apps/app/main.cpp`: link `karaoke::scoring`; the app adapter owns the strategy and transport and feeds it every drained frame. Temporary until `session` (development plan step 12).

## Implementation status

- Implemented in code: shared reference-note types, scoring strategy and segmentation, built-in references, bounded MIDI loading with selectable per-channel parts, timestamped capture samples, count-in/reference synthesis, transport controls, transport-to-capture anchor mapping, scoring/transport widgets, lane feedback, and focused unit tests.
- Still pending: device-backed latency acceptance and manual UI/audio playtest; Phase C separation export, C++ ONNX Runtime benchmark, licensed-song/stem quality review, and model go/no-go. See [separation report](../../spikes/separation/REPORT.md). No performance or quality result is inferred without that evidence.

**Demo:** pick a scale, sing it, watch the bars fill and get a score.

## Done criteria

1. `gcc-debug`, `gcc-release`, `clang-debug` and `clang-release` build with 0 warnings and all tests pass.
2. Tests pass under `clang-asan` and `clang-tsan`; `scripts/lint.sh` exits 0.
3. Manual: singing a built-in scale updates bars and score; silence scores 0; an octave below still counts; more than 100 cents off misses.
4. Alignment: with an earcup held to the mic, the reference itself scores near 100.
5. Manual: a valid MIDI file plays; multi-part and corrupt files are rejected; pause, resume and mute work; the UI holds 60 FPS.
6. The spike report has C++ timings and a go/no-go.

## Excluded

ONNX in the main build, session state machine, settings persistence, song import and library, difficulty presets, MIDI track picker.
