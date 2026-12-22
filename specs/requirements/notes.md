# Notes: Ideas and Thoughts Outside the Requirements

These came up during discussion but are not part of v1 requirements.

## Future features
- **Loudness/dynamics scoring** as an additional score dimension.
- **Lyrics** in the end product: synced display from LRC files or LRCLIB.
- **Octave-sensitive scoring** as an option (v1 is octave-invariant).
- **Echo/source cancellation** so the song can play through speakers instead of headphones.
- **Automatic latency calibration** (clap/beep test) instead of a manual offset slider.
- **Instrumental-only playback** (use the separated backing stem) and key/tempo shifting.
- **Multi-singer songs**: duets, harmonies, rap. Unsupported for now.
- **Timbre matching** is much harder than pitch; likely a long-term idea at best.
- **Local leaderboard / player names** for party play.
- **Manual correction** of the reference contour.

## Technical thoughts
- "Close to the singer's voice" is interpreted as pitch + timing; timbre is a different problem.
- Separation is offline and only applies to the source recording. The live mic path needs none while the user uses headphones.
- Caching the vocal stem lets pitch extraction be rerun cheaply without redoing separation.
- Pitch is stored as float MIDI-style values; octave folding happens only in scoring and rendering, so the octave decision stays swappable.
- Notes are derived from the raw contour at load time, so segmenter changes need no re-analysis.
- Scoring runs on the UI thread in v1 behind `IScoringStrategy`; it could move to its own thread if render stalls drop events.
- Separator in a child process protects the UI from crashes and memory spikes of ONNX inference. Pitch extraction runs in-process (could move to the worker via a mode flag).
- Pitch extractors: YIN/McLeod for live (cheap); pYIN or CREPE for offline reference. CREPE is neural and accurate but heavier.
- Separation model choice: htdemucs is high quality but slower on CPU; benchmark lighter models and consider a quality/speed setting.
- Realtime rules: no allocation or locking in the audio callback; use SPSC ring buffers.
- Headphone use avoids the mic hearing the song; otherwise pitch tracking would be polluted.
- Process spawning behind a small interface, even though only Linux is supported.
- A Structurizr DSL model of the module diagram could be generated from the requirements for documentation.
- ImPlot could help debug widgets, but the main Pitch Lane should use `ImDrawList` for full control.

## Process notes
- Unit tests with synthetic sine waves and known note sequences are the cheapest way to validate pitch detection and scoring.
- The `analysis_cli` is intended as a debugging tool before the GUI is wired up.
