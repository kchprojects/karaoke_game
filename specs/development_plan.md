## Plan: Karaoke Pitch Game high-level development plan

Greenfield repo (only specs/requirements/). Deliverable of implementation step: write this plan to specs/development_plan.md (no code). Each iteration later gets its own detail plan.

Rules: one main module per iteration + thin UI/app wiring so it can be playtested. Each iteration ends buildable, tests green, visible demo. Third-party deps added in the iteration that first needs them.

**Phase A: Foundation**
0. System check: script + report. Compiler (C++20; 22.04 GCC 11 has no std::format), CMake, Ninja, git, pkg-config, OpenGL/X11/Wayland/GLEW dev packages, audio stack, ffmpeg, yt-dlp (apt version often outdated), RAM/disk, mic + headphones. Done: all required items pass, versions recorded.
1. Build system + repo init (dep 0): git init, .gitignore, CMake + presets, module library skeletons with downward-only deps, submodule/FetchContent convention, test framework, warnings/sanitizers. Done: fresh clone builds, dummy test passes, empty app runs.

**Phase B: Live-tone PoC (first priority)**
2. core (dep 1): PitchFrame/Pitch/SongAnalysis, SPSC ring buffer, IClock, logging, IPitchDetector + YIN/McLeod with sine tests. Wiring: ImGui docking window, WidgetRegistry, log widget, detector demo on synthetic tone. Demo: window shows detected note of a generated tone.
3. audio (dep 2): miniaudio capture + playback on one clock, realtime-safe callback, tracker thread, device selection. Wiring: level meter, device, latency, raw pitch trace widgets. Demo: sing, see note name/trace live.
4. ui_widgets (dep 3): Pitch Lane defaults to time running left-to-right (future right), with pitch vertical and high at the top; an alternate orientation puts future above now and pitch horizontally (low on the left). The now line defaults to 25% from the past edge and is adjustable. Show the note grid, live trail, octave-folded pitch, and confidence gating. No reference or score. Demo = POC GATE: live tones in UI, latency measured vs ~50 ms target, 60 FPS. Do not proceed until passed.

**Phase C: Game feel and risk**
5. Spike, throwaway (dep 1; parallel with 6): ONNX separation model on target CPU; time, peak RAM, quality, ONNX export feasibility. Output: model choice / go-no-go.
6. scoring (dep 4): IScoringStrategy, note segmentation, octave-invariant pitch + timing, tolerances. Wiring: synthetic/hard-coded reference (optionally audible), reference on lane, hit/miss, live score. Demo: sing a scale, get score.

**Phase D: Real songs**
7. ingest (dep 3): IProcessRunner, ffmpeg/yt-dlp wrappers, resample, playback copy, errors. Wiring: import path/URL field. Demo: import, hear song, sing along with live trace.
8. analysis_core (dep 2,5,7): separation (ORT) + offline pitch extraction with smoothing/octave cleanup; analysis_cli dumps JSON/CSV. Wiring: app loads dumped contour. Demo: first scored singing on a real song.
9. separator_worker (dep 8): child process, JSON-line progress, exit codes, kill. Wiring: progress bar, stem playback toggle (debug). Demo: separation from UI without freeze.
10. library (dep 2; used after 8): cache, metadata, stem path, raw contour, version tag, invalidation. Wiring: library browser; analysis_cli writes to cache. Demo: pick cached song, sing.
11. analysis_client (dep 7,9,10): jthread job queue, ingest->worker->pitch->cache, progress/cancel, rerun pitch only. Wiring: analysis queue widget. Demo: URL to playable song entirely in GUI.
12. session (dep 6,11): state machine, transport, sync, tracker->scorer wiring moved out of app, summary. Wiring: transport + summary widgets. Demo: full song loop.

**Phase E**
13. app finalization (dep 12): settings JSON, latency offset slider, tolerance tuning, layout persistence, robustness, acceptance criteria (req §9) walkthrough. Demo: party rehearsal.

**Points for detail plans (requirements gaps)**
- Pitch detector must live in core (shared by audio and analysis_core; they can't depend on each other).
- analysis_client needs a dep on analysis_core (in-process pitch extraction), missing in §4.1 diagram.
- IProcessRunner: place in ingest (analysis_client already depends on it).
- GLEW git repo lacks generated sources: use system package or release archive.
- ui_widgets depends only on core: view-model interfaces for library/analysis defined in core or ui_widgets, app adapts.

Decisions: PoC shows live voice only; scoring (synthetic) before real songs; separation spike after PoC.
