# Phase A: Foundation (system check and build skeleton)

Status: approved.

Covers steps 0 and 1 of [development_plan.md](../../development_plan.md). Result: verified machine, a fresh clone builds with GCC 11 and Clang 15, one test passes, console apps print their version. No audio, GUI or ML code.

## Verified facts (2026-12-22)

- Ubuntu 22.04.5, Ryzen 7 PRO 5850U, ~30 GiB RAM.
- Present: g++ 11, clang-15, clang-format-15, clang-tidy-15, run-clang-tidy-15, apt CMake 3.22 (plus snap CMake 4.5.2), git, pkg-config, python3.11; dev files for GL, GLEW, X11/Xrandr/Xinerama/Xcursor/Xi, Wayland, xkbcommon, ALSA; PipeWire/PulseAudio.
- Missing: ninja, ffmpeg, yt-dlp, deno. Installed Node 20 is too old for yt-dlp.
- yt-dlp needs Python 3.11+, a JavaScript runtime (Deno >= 2.3) and yt-dlp-ejs (from the `[default]` extra).
- Git repo: branch `main`, no commits, origin `git@github.com:kchprojects/karaoke_game.git`.

## Install commands

The user runs these; the check script only prints them.

```bash
sudo apt update
sudo apt install build-essential cmake git pkg-config curl unzip ninja-build \
  clang-15 clang-format-15 clang-tidy-15 \
  libgl1-mesa-dev libglew-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
  libwayland-dev libxkbcommon-dev wayland-protocols libasound2-dev \
  ffmpeg pipx python3.11 python3.11-venv

pipx install --python python3.11 "yt-dlp[default]"
pipx ensurepath

mkdir -p ~/.local/bin && cd /tmp
curl -fLO https://github.com/denoland/deno/releases/latest/download/deno-x86_64-unknown-linux-gnu.zip
curl -fLO https://github.com/denoland/deno/releases/latest/download/deno-x86_64-unknown-linux-gnu.zip.sha256sum
sha256sum -c deno-x86_64-unknown-linux-gnu.zip.sha256sum && unzip -o deno-x86_64-unknown-linux-gnu.zip -d ~/.local/bin
```

Log out and in afterwards so `PATH` updates. Later upgrades: `pipx upgrade yt-dlp`, `deno upgrade`.

## Steps

### A0. Repo preparation

1. `git fetch origin`. If origin has commits, stop and ask. Check that git `user.name` and `user.email` are set.
2. Add `.gitignore` (`build/`, `.cache/`, `CMakeUserPresets.json`, `compile_commands.json`). Commit it with `development_plan.md` and `specs/`.

### A1. System check (after A0)

3. Write `scripts/check_system.sh`: bash, no sudo, installs nothing. Each line is PASS/WARN/FAIL with the detected version or path and, on FAIL, the install command. Exit 1 on any FAIL. `--report <file>` also writes the output to a file.
   - FAIL checks:
     - Ubuntu >= 22.04
     - `g++-11` and `clang++-15` compile and run a C++20 snippet
     - cmake >= 3.22 (print its path, since apt and snap versions both exist)
     - ninja, git, pkg-config
     - pkg-config modules: `gl glew x11 xrandr xinerama xcursor xi wayland-client wayland-cursor wayland-egl xkbcommon alsa`
     - wayland-scanner, wayland-protocols
     - `clang-format-15`, `clang-tidy-15`, `run-clang-tidy-15`
     - ffmpeg, ffprobe, yt-dlp, deno >= 2.3
     - `yt-dlp --verbose` header lists `yt_dlp_ejs` and a deno JS runtime
     - sound server answers `pactl info`; at least one sink and one non-monitor source
   - WARN checks: MemTotal < 15 GiB; free disk on the repo filesystem < 10 GiB.
   - `--online <URL>`: optional `yt-dlp --simulate` on a user-supplied YouTube URL (URL passed quoted after `--`).
   - The script prints the manual mic/headphone check: `arecord -d 5 -f cd /tmp/mic_test.wav`, then `aplay /tmp/mic_test.wav`.
4. The user runs the install commands. Rerun until there is no FAIL, do the manual audio check, save the report to `specs/features/phase_a_system_report.txt`. Commit.

### A2. Build system (after A1)

5. Add submodule `external/Catch2` (`https://github.com/catchorg/Catch2.git`) pinned at tag `v3.16.1`.
6. Root `CMakeLists.txt`: `cmake_minimum_required` 3.22; project `karaoke_game` VERSION 0.1.0, LANGUAGES CXX; C++20 required, extensions off; export compile commands; options `KARAOKE_BUILD_TESTS=ON`, `KARAOKE_WARNINGS_AS_ERRORS=ON`.
7. `cmake/CompilerWarnings.cmake`: interface target `karaoke_warnings` with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual`, plus `-Werror` if the option is on. Linked PRIVATE to project targets only. Mark Catch2 include directories as SYSTEM through target properties (`add_subdirectory(... SYSTEM)` needs CMake 3.25).
8. `CMakePresets.json` schema version 3; configure, build and test presets `gcc-debug`, `gcc-release`, `clang-debug`, `clang-release`; Ninja; explicit compiler `g++-11` / `clang++-15`; binaryDir `build/<preset>`.

### A3. Module skeletons (after A2)

9. For each module: `libs/<module>/{CMakeLists.txt, include/karaoke/<module>/<module>.hpp, src/<module>.cpp}`; static target `karaoke_<module>`, alias `karaoke::<module>`; one placeholder function `module_name()` in namespace `karaoke::<module>`. `core` also generates a version header from the project VERSION.

   `core` is linked PUBLIC, all other dependencies PRIVATE.

   | Module | Depends on |
   |---|---|
   | `core` | none |
   | `ingest`, `library`, `audio`, `scoring`, `analysis_core`, `ui_widgets` | `core` |
   | `analysis_client` | `library`, `ingest`, `analysis_core`, `core` |
   | `session` | `audio`, `scoring`, `library`, `core` |

10. Executables, each printing name and version and exiting 0:

    | Directory | Target | Links |
    |---|---|---|
    | `apps/app` | `karaoke_game` | `ui_widgets`, `session`, `analysis_client`, `audio`, `scoring`, `library`, `ingest`, `core` |
    | `apps/separator_worker` | `separator_worker` | `analysis_core` |
    | `apps/analysis_cli` | `analysis_cli` | `analysis_client`, `analysis_core` |

11. `tests/CMakeLists.txt` and `tests/core/smoke_test.cpp`: link `karaoke::core` and `Catch2::Catch2WithMain`, assert version == "0.1.0", register with `catch_discover_tests`. Commit.

### A4. Quality tooling (after A2, can run alongside A3; verification needs A3)

12. `.clang-format`: `BasedOnStyle: LLVM`, `IndentWidth: 4`, `ColumnLimit: 100`, `Standard: c++20`.
13. `.clang-tidy`:
    - Checks: `bugprone-*`, `clang-analyzer-*`, `performance-*`, `modernize-*`, `readability-*`.
    - Disabled: `modernize-use-trailing-return-type`, `readability-magic-numbers`, `readability-identifier-length`, `bugprone-easily-swappable-parameters`.
    - `WarningsAsErrors: '*'`; `HeaderFilterRegex` limited to `libs/` and `apps/`.
    - Naming: namespaces, functions, variables, parameters, members and constants `lower_case`; private/protected members end with `_`; classes, structs, enums, enum values, type aliases and template parameters `CamelCase` (PascalCase).
    - `tests/.clang-tidy` inherits and disables only checks triggered by Catch2 macros.
14. `scripts/lint.sh`: `clang-format-15 --dry-run --Werror` and `run-clang-tidy-15 -p build/clang-debug` over `libs/`, `apps/`, `tests/` (never `external/`).
15. Short `README.md`: prerequisites (point to the check script), clone with `--recurse-submodules`, preset commands, lint, dependency convention (submodule in `external/<name>` pinned to a release tag; `FetchContent` with `URL_HASH` only for ONNX Runtime and the model, added later). Commit.

## Done criteria

1. `scripts/check_system.sh` exits 0; report committed.
2. `git clone --recurse-submodules <repo> /tmp/kg_fresh`, then for all 4 presets `cmake --preset P && cmake --build --preset P && ctest --preset P` with 0 warnings and 1/1 test passing.
3. `karaoke_game`, `separator_worker` and `analysis_cli` print "... 0.1.0" and exit 0.
4. `scripts/lint.sh` exits 0.
5. Temporary negative checks, then reverted: including a `scoring` header from `ui_widgets` fails to compile; an unused variable fails the build; a badly named function fails lint.
6. `git log` shows local commits; nothing pushed (the user pushes).

## Decisions

- From user: CMake 3.22 minimum; GCC 11 and Clang 15; Catch2 v3 submodule; console-only app; warnings as errors, clang-format, clang-tidy; namespace `karaoke`; LLVM format, 4 spaces, 100 columns; snake_case functions and variables; yt-dlp via pipx; Deno; local commits only.
- Excluded: ASan/UBSan/TSan presets (the development plan mentions sanitizers), CI, GLFW/GLEW/ImGui/miniaudio/spdlog/JSON/ONNX (added when first needed).
- Planner choices: `libs/ apps/ tests/ external/ scripts/` layout; PascalCase types; nested `karaoke::<module>` namespaces; RAM/disk warning thresholds; clang-tidy check list; `analysis_client` -> `analysis_core` dependency (from development plan notes); README.
- Because of snake_case, later interfaces are spelled e.g. `song_position_seconds()`, not `songPositionSeconds()` as in the requirements.
