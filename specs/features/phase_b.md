# Phase B: Live-tone proof of concept

Status: approved.

Covers steps 2, 3 and 4 of [development_plan.md](../development_plan.md) (`core`, `audio`, `ui_widgets`), using [requirements.md](../requirements/requirements.md) as reference. Result: sing into the mic and see the note move on a Pitch Lane, with latency measured and the POC gate passed. No reference contour, score or songs.

## Prerequisite

[Phase A](phase_a.md) is committed (`ded104f`) and its system report is saved in [phase_a_system_report.txt](phase_a_system_report.txt). Its done criteria must hold before B1 starts.

## Decisions

- From user: live voice only (the development plan overrides requirements §8 milestone 4); own YIN in `core`.
- From user: Bluetooth headphones with a wired, USB or laptop mic. The latency gate covers mic-to-screen only; Bluetooth output delay is measured and recorded for a later offset.
- From user: playback offers a test tone and mic monitoring, both off by default.
- From user: latency is verified by a computed estimate plus a loopback measurement.
- From user: Pitch Lane defaults to time running left to right (future right), switchable to future on top and now at the bottom. This overrides FR-4.1. The now line sits about 25% from the past edge and is adjustable.
- From user: Pitch Lane defaults to octave-folded pitch, with a toggle for an unwrapped five-octave A1–A6 display; GUI forced to X11 (XWayland); ImPlot for debug plots.
- From user: ASan/UBSan and TSan presets; local commit per step, nothing pushed by the implementer.
- Planner choices: third-party libraries as pinned submodules (`spdlog`, GLFW, Dear ImGui docking, ImPlot, `miniaudio`), system GLEW; detector and latency starting values below.

## Latency risk

A rough estimate puts untuned mic-to-screen latency at 50-60 ms against the target of about 50 ms, so tuning at the gate is likely.

## Steps

### B0. Documents (blocks all other steps)

1. In [development_plan.md](../development_plan.md) (step 4) and [requirements.md](../requirements/requirements.md) (FR-4.1), update the Pitch Lane orientation to match the decision above. Commit.

### B1. Core and window shell (after B0)

Steps 4-6 can run alongside steps 2-3.

2. Add submodules `spdlog`, `glfw`, `imgui` (docking tag) and `implot` (compatible with that ImGui), pinned to release tags. Add `cmake/ThirdParty.cmake`: SYSTEM includes, no `karaoke_warnings`; static targets for ImGui (with GLFW and OpenGL3 backends) and ImPlot; `GLFW_BUILD_WAYLAND=OFF`; third-party docs, tests and examples off; find OpenGL and system GLEW.
3. Add a sanitizer option to the root `CMakeLists.txt` and presets `clang-asan` (ASan and UBSan) and `clang-tsan`.
4. `core` types:
   - `Pitch`: float MIDI value; Hz conversion, pitch class, note name, cents.
   - `PitchFrame{t, pitch, confidence}` with an explicit unvoiced state.
   - `SongAnalysis`: metadata, contour, analysis version tag.
   - `IClock::song_position_seconds()`.
5. `SpscRingBuffer<T>`: fixed power-of-two capacity, lock-free with acquire/release ordering, bulk push and pop, never blocks, counts overflows.
6. Logging wrapper over `spdlog` with an in-memory ring sink for the log widget. Never called from the audio callback.
7. `IPitchDetector` and `YinDetector` (after step 4). Starting values: 48 kHz, 70-1100 Hz, integration window 1024, hop 480, threshold about 0.15, RMS silence gate, parabolic interpolation. No allocation after construction.
8. Tests: note conversions; ring buffer including a two-thread test; YIN sines across the range within ±5 cents, harmonic-rich tones without octave errors, silence and noise unvoiced.
9. App shell and `ui_widgets` base (after steps 2, 6 and 7):
   - GLFW/GLEW/ImGui docking main loop with vsync.
   - `IWidget`, `WidgetRegistry` with a visibility menu, command queue, read-only view-model interfaces.
   - Log widget and a synthetic-tone demo widget (frequency slider, detected note).
   - `karaoke_game --version` prints "karaoke_game 0.1.0" and exits 0.
   - Add `imgui.ini` to `.gitignore`.

**Demo:** the window shows the detected note of a generated tone.

### B2. Audio (after B1)

10. Add the `miniaudio` submodule; compile its implementation in one isolated file without project warnings.
11. Device-independent callback processor: mono capture to ring buffer; playback of silence plus optional tone, mic monitor and loopback click; atomics for peak, RMS and frame counter. No allocation, locks or logging.
12. `AudioEngine`: device enumeration; separate input and output selection; 48 kHz float duplex device with low-latency profile; start, stop and reconfigure; error and disconnect reporting; reports actual period sizes and backend. Backend selectable (PulseAudio/PipeWire by default, or ALSA). `IClock` implementation from the device frame counter, with a latency offset field (0 by default).
13. `PitchTracker` on a `std::jthread`: drain the ring buffer, keep a sliding window, run YIN each hop, timestamp from the capture frame index, push frames to the UI through an SPSC buffer.
14. Widgets (after the interfaces of steps 12 and 13):
    - Audio device: selection, tone and monitor toggles, note that Bluetooth monitoring is audibly delayed.
    - Level meter.
    - Raw pitch trace (ImPlot).
    - Latency: period sizes, window, hop, frame time, overflow counts.
15. Tests: callback processor with plain buffers; engine and tracker with the `miniaudio` null backend; run under TSan.

**Demo:** sing and see the note name and trace.

**Manual check:** select Bluetooth headphones as output and a non-Bluetooth mic explicitly (using the Bluetooth mic switches the headset to a low-quality profile). Run for 10 minutes and confirm that two separate devices cause no drift or growing overflow count.

### B3. Pitch Lane (after B2)

16. `LaneTransform` as pure functions: (time, folded or full-range pitch) to screen for both orientations; now position (default 0.25 from the past edge); visible seconds; split trails at the octave wrap only in folded mode.
17. `PitchLaneWidget` drawn with `ImDrawList`:
    - Folded mode: 12 notes labelled C to B. Unwrapped mode: adjustable A-octave range (default A1–A6), labelled at each A.
    - Default orientation: time horizontal with future right, pitch vertical with high on top.
    - Alternative: future on top and past below, pitch horizontal with low on the left.
    - Now line, live dot with note name and cents, trail with gaps when unvoiced.
    - Confidence threshold slider, orientation toggle, octave-fold toggle, low/high octave range sliders, now-position slider.
    - The future side stays empty.
18. Tests: transform in both orientations, folding, wrap splitting, confidence gating.

Orientation, device choice and slider values are not saved between runs (settings JSON is step 13 of the development plan). Only the window layout persists, through `imgui.ini`.

### B4. Latency and POC gate (after B3)

19. Loopback measurement started from the latency widget: play a click, detect its onset in the capture, repeat, report median and spread. Fail with a clear message if the click is not detected.
20. Compute mic-to-screen = input latency + detector delay (half analysis span + half hop + compute) + UI wait and render + display (one refresh).
    - Input latency = round trip through the built-in speakers minus the reported output buffer. This errs on the high side.
    - Bluetooth output delay = round trip with an earcup held to the mic minus input latency. Recorded only.
21. If over about 50 ms, tune in this order: period size, backend, hop, analysis window (minimum frequency), vsync mode.
22. Write the results to `specs/features/phase_b_latency.md`, update `README.md`, run the full verification and commit. If the gate still fails, stop and ask the user.

## Notes for implementation

- `add_karaoke_module()` in the root [CMakeLists.txt](../../CMakeLists.txt) compiles only `src/<module>.cpp`; add further sources per module.
- `ui_widgets` depends only on `core` (plus third-party GUI libraries); `apps/app` wires it to `audio`.
- Add test directories for `audio` and `ui_widgets` under `tests/`.

## Done criteria

1. `gcc-debug`, `gcc-release`, `clang-debug` and `clang-release` build with 0 warnings and all tests pass.
2. Tests pass under `clang-asan` and `clang-tsan`.
3. `scripts/lint.sh` exits 0.
4. A fresh `git clone --recurse-submodules` builds.
5. Manual: a sung scale matches a tuner; the orientation toggle works; the dock layout persists; the UI holds 60 FPS; disconnecting Bluetooth shows an error without a crash.
6. Mic-to-screen latency of about 50 ms or less is recorded. Scoring work (development plan step 6) does not start before this.

## Excluded

Reference contour, scoring, song or file playback, settings JSON, latency offset slider, McLeod, full-range pitch view, native Wayland, CI.
