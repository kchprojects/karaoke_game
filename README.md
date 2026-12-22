# karaoke_game

Linux C++20 live pitch-lane proof of concept. Sing into the selected microphone to see the detected
note and octave-folded trail; use the synthetic-tone demo to verify YIN without audio hardware.
Check system prerequisites with
[`scripts/check_system.sh`](scripts/check_system.sh); it reports missing tools and packages without
installing anything. See [Phase A](specs/features/phase_a.md) for the full setup checklist and
[Phase B](specs/features/phase_b.md) for scope and manual acceptance checks.

Clone with submodules enabled: `git clone --recurse-submodules <repo-url>`. Configure, build and test
with any preset: `cmake --preset gcc-debug`, `cmake --build --preset gcc-debug`, and
`ctest --preset gcc-debug`. Available presets are `gcc-debug`, `gcc-release`, `clang-debug`, and
`clang-release`, plus `clang-asan` and `clang-tsan`. Run `scripts/lint.sh` after configuring and
building `clang-debug`.

Run `build/<preset>/apps/app/karaoke_game --version` for the version check. Launch the app without
arguments for the dockable UI. Audio capture and playback start only after choosing devices and
pressing **Start audio**; test tone and microphone monitoring default to off. The Pitch Lane defaults
to time left-to-right and can be switched to future-on-top. Bluetooth headphone monitoring is
delayed; choose a wired, USB, or laptop microphone explicitly.

The software latency estimator and five-click loopback median/spread are available in the **Latency**
widget. The physical mic-to-screen acceptance gate is tracked in
[Phase B latency results](specs/features/phase_b_latency.md); it requires a manual run on the target
audio devices and is not inferred from the null-backend tests.

Third-party dependencies belong in `external/<name>` as submodules pinned to release tags. Use
`FetchContent` with `URL_HASH` only for ONNX Runtime and the model when those are introduced.