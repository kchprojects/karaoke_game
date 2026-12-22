# karaoke_game

Linux C++20 karaoke pitch game foundation. Check system prerequisites with
[`scripts/check_system.sh`](scripts/check_system.sh); it reports missing tools and packages without
installing anything. See [Phase A](specs/features/phase_a.md) for the full setup checklist.

Clone with submodules enabled: `git clone --recurse-submodules <repo-url>`. Configure, build and test
with any preset: `cmake --preset gcc-debug`, `cmake --build --preset gcc-debug`, and
`ctest --preset gcc-debug`. Available presets are `gcc-debug`, `gcc-release`, `clang-debug`, and
`clang-release`. Run `scripts/lint.sh` after configuring and building `clang-debug`.

Third-party dependencies belong in `external/<name>` as submodules pinned to release tags. Use
`FetchContent` with `URL_HASH` only for ONNX Runtime and the model when those are introduced.