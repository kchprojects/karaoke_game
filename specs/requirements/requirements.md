# Requirements: Karaoke Pitch Game (working title)

Status: agreed through discussion; ready for planning agent.
Audience: planning agent that will break this into implementation tasks.

## 1. Product summary

A desktop game for a personal party (author + a few friends), one singer at a time.
The user imports a song (audio file or YouTube link). The program analyzes it offline and
extracts the singer's pitch contour. During play, the original song plays in the user's
headphones, the user sings into a microphone, and the program shows in real time how close
the user's pitch and timing are to the original singer's, with live scoring.

## 2. Scope

### 2.1 In scope (v1 / PoC)
- Import from local audio file or YouTube URL.
- Offline analysis: vocal separation -> reference pitch contour. Results cached on disk.
- Live microphone capture with low latency and real-time pitch detection.
- Real-time visualization of reference contour and live user pitch.
- Live scoring of **pitch** and **timing**; end-of-song summary derived from live scoring.
- Dockable ImGui UI with standalone widgets.
- Song library (cached songs).
- Headless CLI to analyze a file and dump the contour.

### 2.2 Out of scope for v1 (planned or possible later)
- Loudness/dynamics scoring.
- Lyrics display and sync (wanted in end product, not in PoC).
- Echo/source-sound cancellation (user wears headphones).
- Timbre matching.
- Multi-singer songs (duets, harmonies, rap): unsupported; one singer assumed.
- Octave-sensitive scoring (v1 treats same pitch class in any octave as correct; must be switchable later).
- Platforms other than Linux; licensing concerns (personal project).
- Leaderboards/player profiles (not required).

## 3. Constraints and targets

| Item | Requirement |
|---|---|
| Language/standard | C++20 |
| Build | CMake; third-party libs as git submodules where possible; ONNX Runtime and model via `FetchContent`/download |
| OS | Ubuntu 22.04 and newer, desktop |
| GUI | Dear ImGui (docking branch) with GLFW + GLEW backend |
| Hardware | CPU only (Ryzen 7 PRO class), max 16 GB RAM, no GPU |
| Libraries | Lightweight; models must run on CPU |
| Analysis time | A few minutes per song acceptable; faster is better |
| Live latency | Low latency is key; target mic-to-screen under ~50 ms (to be validated), UI at 60 FPS or higher |

## 4. Architecture

### 4.1 Libraries (one static library per module)

Dependencies point downward only:

```
app (exe)
 |- ui_widgets --> core
 |- session ----> audio, scoring, library, core
 |- analysis_client --> library, ingest, core   (spawns separator process)
 |- audio ------> core            (miniaudio I/O, live pitch tracker)
 |- scoring ----> core
 |- library ----> core            (cache, JSON)
 '- ingest -----> core            (yt-dlp / ffmpeg wrappers)

separator_worker (exe) --> analysis_core --> core   (ONNX Runtime)
analysis_cli (exe)     --> analysis_client / analysis_core
```

### 4.2 Modules and responsibilities

| Module | Responsibility |
|---|---|
| core | Shared types (`PitchFrame`, `SongAnalysis`, `Pitch`), lock-free SPSC ring buffer, `IClock`, logging, small utilities. No heavy third-party deps. |
| ingest | Turn a file path or YouTube URL into a local audio file; call external `yt-dlp` and `ffmpeg` via a process-spawn wrapper (behind a small interface, Linux-only implementation). Decode and resample to model input format (e.g. 44.1 kHz stereo float WAV). Keep a playback copy. Runs in the app, with progress and error reporting. |
| analysis_core | Pure functions: audio -> vocal stem (ONNX Runtime, htdemucs-class model); stem -> pitch contour (pYIN/YIN, optionally CREPE). |
| separator_worker | Thin executable around separation. Input: normalized WAV path. Output: vocal stem WAV. Progress as line-delimited JSON on stdout. Non-zero exit or timeout = failure. Cancellable by killing process. Does **no** decoding/resampling. |
| analysis_client | Analysis job orchestration on a background thread (`std::jthread`): ingest -> spawn worker -> pitch extraction (in-process, rerunnable on cached stem) -> write cache. Progress and cancellation. |
| library | Song library and cache (JSON or simple binary). Stores metadata, vocal stem path, raw pitch contour, analysis version tag. Invalidates on version change. |
| audio | miniaudio capture + playback on one device clock; realtime audio callback (no allocation, no locks); live pitch tracker (`IPitchDetector`, YIN/McLeod) on its own thread fed by the ring buffer. |
| scoring | `IScoringStrategy`: reference window + live frame -> `ScoreEvent` and running totals. Swappable. Runs on the UI thread in v1. Note segmentation derived at load time from the raw contour. |
| session | Explicit state machine: Idle, Analyzing, Ready, Playing, Paused, Summary. Owns transport, wires tracker to scorer, records results, produces summary. |
| ui_widgets | Standalone dockable ImGui widgets (see 4.4). |
| app | Main loop, GLFW/GLEW/ImGui setup, widget registry, settings, wiring. |

### 4.3 Key interfaces
- `ISongAnalyzer`: file in -> `SongAnalysis` out (metadata, contour, version tag).
- `IPitchDetector`: sample block in -> `PitchFrame{t, pitch, confidence}` out. Used for both live and offline extraction.
- `IScoringStrategy`: evaluation rules are replaceable without touching other modules.
- `IClock`: `songPositionSeconds()` derived from the audio device frame counter; single source of truth for time, includes latency offset.
- `IProcessRunner` (or similar): spawns child processes; Linux implementation only.

### 4.4 UI and widgets
- ImGui docking enabled; layout persisted in the ImGui `.ini` file.
- Each widget is a standalone class with `draw()`; reads state through read-only view models/service interfaces and performs actions via a command queue. Widgets never reference each other directly.
- Widgets register with a `WidgetRegistry`; a menu toggles visibility.
- Initial widget set: Pitch Lane, Transport controls, Live score, Song library browser, Analysis queue/progress, Audio device and settings, Debug widgets (input level, raw pitch trace, latency).

### 4.5 Threading
- Audio callback: copy mic data to ring buffer, fill playback buffer. No allocation/locks.
- Tracker thread: read ring buffer, run pitch detection, push results to a lock-free queue.
- UI thread: poll latest results, run scoring, render.
- Analysis worker: background job via `std::jthread`, atomics for progress; separator in a child process.

### 4.6 Data flow
- Offline: source -> ingest (download, decode, resample) -> separator_worker -> vocal stem -> pitch extraction -> contour -> cache.
- Live: mic -> audio I/O -> ring buffer -> live pitch tracker -> scoring (against cached contour, aligned via `IClock`) -> pitch lane renderer.

## 5. Functional requirements

### FR-1 Import
- FR-1.1 Accept a local audio file (at least MP3, WAV, FLAC, OGG via ffmpeg/miniaudio).
- FR-1.2 Accept a YouTube URL via external `yt-dlp`; fail gracefully with a clear message if tools are missing or download fails.
- FR-1.3 Analysis runs in the background with progress bar and cancel; multiple songs can be queued.

### FR-2 Analysis
- FR-2.1 Extract the vocal stem on CPU within the 16 GB RAM budget; separator runs as child process.
- FR-2.2 Compute pitch contour (time, pitch as float MIDI-style value, confidence), with smoothing and octave-jump cleanup.
- FR-2.3 Cache stem path and raw contour; notes are derived at load time (changing the segmenter must not require re-analysis).
- FR-2.4 Cache entries carry an analysis version tag; mismatch triggers re-analysis (or re-run of the pitch step only, if the stem is cached).

### FR-3 Playback and capture
- FR-3.1 Play the original song through the selected output device (user wears headphones).
- FR-3.2 Capture microphone through the selected input device; device selection in settings.
- FR-3.3 Song position comes from one clock tied to the audio device; includes a configurable latency offset (manual slider in v1).

### FR-4 Visualization
- FR-4.1 Pitch Lane defaults to **horizontal axis = time** (past left, future right) and **vertical axis = octave-folded pitch** (high at top); the alternate orientation puts future above now and pitch horizontally (low at left). The now line defaults to 25% from the past edge and is adjustable. Shows a reference contour when one exists and the user's live pitch with trail.
- FR-4.2 Pitch is displayed octave-folded by default in v1 (same pitch class = same position), with a display toggle for an unwrapped A-octave range defaulting to A1–A6 and adjustable via low/high octave sliders. Folding does not change stored pitch values.
- FR-4.3 Drawing via `ImDrawList`; UI at 60 FPS or higher.
- FR-4.4 Visual feedback on hit/miss in real time.

### FR-5 Scoring
- FR-5.1 Live scoring of pitch accuracy and timing, computed frame-by-frame (or per note) on the UI thread through `IScoringStrategy`.
- FR-5.2 Octave-invariant comparison in v1; switchable later.
- FR-5.3 Silent/unvoiced reference regions are not scored as hits (exact penalty rules are a tunable detail).
- FR-5.4 Running score displayed live; end-of-song summary derived from the live score events.
- FR-5.5 Tolerances and rules are configurable parameters (defaults to be tuned; initial suggestion around +-50 to +-100 cents).

### FR-6 Library and persistence
- FR-6.1 Songs cached on disk (JSON or simple binary); a library browser lists them.
- FR-6.2 Settings (devices, latency offset, tolerance, paths) persisted as JSON.

### FR-7 Headless tooling
- FR-7.1 `analysis_cli` analyzes a file and dumps the contour (e.g. JSON/CSV) without the GUI.

## 6. Non-functional requirements
- NFR-1 Low latency: audio callback is realtime-safe; pitch detection frame size around 10-20 ms hop; measure and display end-to-end latency in a debug widget.
- NFR-2 Lightweight: minimal dependencies, header-only/single-file where reasonable.
- NFR-3 Testability: libraries usable headless; unit tests (GoogleTest or Catch2 via FetchContent/submodule) for scoring and pitch detection using synthetic signals (sine waves, known note sequences).
- NFR-4 Robustness: worker crash/timeout must not crash the UI.
- NFR-5 Maintainability: strict module boundaries (see 4.1); evaluation details and features must be changeable without restructuring.

## 7. Candidate third-party libraries

| Purpose | Candidate | Integration |
|---|---|---|
| Audio I/O, decoding | miniaudio | submodule (single file) |
| Live pitch | YIN/McLeod header-only implementation (or aubio) | submodule / vendored |
| Offline pitch | pYIN/YIN, optional CREPE | own code / model via ONNX |
| FFT | pocketfft or KissFFT | submodule |
| Vocal separation | htdemucs-class model via ONNX Runtime (CPU) | FetchContent/download |
| JSON | nlohmann/json | submodule/FetchContent |
| Logging | spdlog | submodule/FetchContent |
| GUI | Dear ImGui (docking), GLFW, GLEW; optional ImPlot for debug plots | submodules |
| YouTube / media | yt-dlp, ffmpeg | external system processes, not linked |
| Tests | GoogleTest or Catch2 | FetchContent/submodule |

Planning agent should verify each choice (maintenance status, Ubuntu 22.04 compatibility, CPU performance of the ONNX model) and pin versions.

## 8. Suggested milestones (for the planning agent to refine)
1. Skeleton: CMake with library layout, ImGui docking window, widget registry, core types, logging.
2. Audio: miniaudio capture+playback with ring buffer, level meter widget, latency readout.
3. Live pitch: YIN/McLeod tracker, raw pitch trace widget, synthetic-signal tests.
4. **PoC milestone:** live pitch line moves on the Pitch Lane from the mic against a hard-coded/synthetic reference, with a basic live score.
5. Offline analysis: ingest, separator_worker, pitch extraction, cache, `analysis_cli`.
6. Full session loop: library, state machine, playback sync, summary.
7. Polish: latency calibration, settings, tuning of scoring.

## 9. Acceptance criteria (high level)
- A user can import a file or YouTube link, wait for analysis, then sing along and see live pitch/timing feedback with a final summary.
- Analysis of a typical 3-4 minute song completes in a few minutes on a Ryzen 7 PRO class CPU within 16 GB RAM.
- The UI remains responsive during analysis; worker failure shows an error but does not crash the app.
- Live feedback feels immediate (target under ~50 ms mic-to-screen; to be measured).
- Layout is dockable and persists between sessions.
- Scoring rules can be changed by swapping `IScoringStrategy` without touching other modules.

## 10. Open items (tunable details, not blockers)
- Exact definition of timing score (onset offset vs. in-note presence), per-frame vs. per-note scoring.
- Default tolerances and difficulty levels.
- Pitch axis range (fixed vs. auto-fit/transposition).
- Final choice of separation model and pitch extractor after benchmarking.
- Automatic latency calibration (manual offset only in v1).
