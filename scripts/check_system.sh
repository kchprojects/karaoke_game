#!/usr/bin/env bash
set -uo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
report_file=""
online_url=""
failures=0

usage() {
    printf 'Usage: %s [--report FILE] [--online URL]\n' "${0##*/}"
}

while (($# > 0)); do
    case "$1" in
        --report)
            if (($# < 2)); then
                usage >&2
                exit 2
            fi
            report_file="$2"
            shift 2
            ;;
        --online)
            if (($# < 2)); then
                usage >&2
                exit 2
            fi
            online_url="$2"
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            usage >&2
            exit 2
            ;;
    esac
done

if [[ -n "$report_file" ]]; then
    report_dir="$(dirname "$report_file")"
    mkdir -p "$report_dir"
    exec > >(tee "$report_file")
fi

tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

pass() {
    printf 'PASS | %s | %s\n' "$1" "$2"
}

warn() {
    printf 'WARN | %s | %s\n' "$1" "$2"
}

fail() {
    printf 'FAIL | %s | %s | Install/fix: %s\n' "$1" "$2" "$3"
    failures=$((failures + 1))
}

version_at_least() {
    local actual="$1"
    local required="$2"
    [[ "$(printf '%s\n' "$required" "$actual" | sort -V | head -n 1)" == "$required" ]]
}

check_command() {
    local command_name="$1"
    local install_command="$2"
    local found
    if found="$(command -v "$command_name")"; then
        local detail="$found"
        case "$command_name" in
            ninja) detail+=" ($(ninja --version))" ;;
            git) detail+=" ($(git --version | awk '{print $3}'))" ;;
            pkg-config) detail+=" ($(pkg-config --version))" ;;
            wayland-scanner) detail+=" ($($command_name --version 2>&1 | head -n 1))" ;;
            clang-format-15|clang-tidy-15|run-clang-tidy-15) detail+=" ($($command_name --version 2>&1 | head -n 1))" ;;
            ffmpeg|ffprobe) detail+=" ($($command_name -version 2>&1 | head -n 1))" ;;
            yt-dlp) detail+=" ($($command_name --version 2>&1 | head -n 1))" ;;
            deno) detail+=" ($($command_name --version 2>&1 | head -n 1))" ;;
        esac
        pass "$command_name" "$detail"
        return 0
    fi
    fail "$command_name" "not found on PATH" "$install_command"
    return 1
}

printf 'Phase A system check — %s\n' "$(date -Is)"
printf 'Repository: %s\n' "$repo_root"

if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    if [[ "${ID:-}" == ubuntu ]] && version_at_least "${VERSION_ID:-0}" 22.04; then
        pass "Ubuntu" "${PRETTY_NAME:-Ubuntu ${VERSION_ID}}"
    else
        fail "Ubuntu >= 22.04" "detected ${PRETTY_NAME:-unknown OS}" \
            'use Ubuntu 22.04 or newer'
    fi
else
    fail "Ubuntu >= 22.04" "/etc/os-release unavailable" 'use Ubuntu 22.04 or newer'
fi

check_cpp_compiler() {
    local compiler="$1"
    local install_command="$2"
    local compiler_path
    if ! compiler_path="$(command -v "$compiler")"; then
        fail "$compiler C++20" "compiler not found" "$install_command"
        return
    fi
    local executable="$tmp_dir/${compiler//[^[:alnum:]]/_}"
    local source='int main() { constexpr int value = 20; return value == 20 ? 0 : 1; }'
    if printf '%s\n' "$source" | "$compiler_path" -std=c++20 -x c++ - -o "$executable" \
        >"$tmp_dir/compiler.log" 2>&1 && "$executable"; then
        pass "$compiler C++20" "$compiler_path ($($compiler_path --version | head -n 1)); compiled and ran"
    else
        local diagnostic
        diagnostic="$(tr '\n' ' ' < "$tmp_dir/compiler.log" | cut -c1-240)"
        fail "$compiler C++20" "compile/run failed: ${diagnostic:-execution failed}" "$install_command"
    fi
}

check_cpp_compiler g++-11 'sudo apt install g++-11'
check_cpp_compiler clang++-15 'sudo apt install clang-15'

if cmake_path="$(command -v cmake)"; then
    cmake_version="$(cmake --version | awk 'NR == 1 {print $3}')"
    if version_at_least "$cmake_version" 3.22; then
        pass "CMake >= 3.22" "$cmake_path ($cmake_version)"
    else
        fail "CMake >= 3.22" "$cmake_path ($cmake_version)" 'sudo apt install cmake'
    fi
else
    fail "CMake >= 3.22" "not found on PATH" 'sudo apt install cmake'
fi

check_command ninja 'sudo apt install ninja-build' || true
check_command git 'sudo apt install git' || true
check_command pkg-config 'sudo apt install pkg-config' || true

pkg_modules=(gl glew x11 xrandr xinerama xcursor xi wayland-client wayland-cursor wayland-egl xkbcommon alsa)
missing_modules=()
for module in "${pkg_modules[@]}"; do
    if pkg-config --exists "$module" 2>/dev/null; then
        pass "pkg-config $module" "$(pkg-config --modversion "$module")"
    else
        missing_modules+=("$module")
    fi
done
if ((${#missing_modules[@]} > 0)); then
    fail "pkg-config modules" "missing: ${missing_modules[*]}" \
        'sudo apt install libgl1-mesa-dev libglew-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libwayland-dev libxkbcommon-dev libasound2-dev'
fi

check_command wayland-scanner 'sudo apt install libwayland-dev' || true
if pkg-config --exists wayland-protocols 2>/dev/null; then
    pass "wayland-protocols" "$(pkg-config --modversion wayland-protocols)"
else
    fail "wayland-protocols" "pkg-config module not found" 'sudo apt install wayland-protocols'
fi

check_command clang-format-15 'sudo apt install clang-format-15' || true
check_command clang-tidy-15 'sudo apt install clang-tidy-15' || true
check_command run-clang-tidy-15 'sudo apt install clang-tidy-15' || true
check_command ffmpeg 'sudo apt install ffmpeg' || true
check_command ffprobe 'sudo apt install ffmpeg' || true

if command -v deno >/dev/null 2>&1; then
    deno_version="$(deno --version | awk 'NR == 1 {print $2}')"
    if version_at_least "$deno_version" 2.3; then
        pass "Deno >= 2.3" "$(command -v deno) ($deno_version)"
    else
        fail "Deno >= 2.3" "$(command -v deno) ($deno_version)" \
            'install Deno >= 2.3; see specs/features/phase_a.md'
    fi
else
    fail "Deno >= 2.3" "not found on PATH" 'install Deno >= 2.3; see specs/features/phase_a.md'
fi

if command -v yt-dlp >/dev/null 2>&1; then
    pass "yt-dlp" "$(command -v yt-dlp) ($(yt-dlp --version 2>&1 | head -n 1))"
    yt_verbose="$(yt-dlp --verbose --simulate 2>&1 || true)"
    if grep -Eiq 'yt[-_]dlp[-_]ejs' <<<"$yt_verbose"; then
        pass "yt-dlp EJS" "verbose header reports yt_dlp_ejs"
    else
        fail "yt-dlp EJS" "yt-dlp verbose header does not report yt_dlp_ejs" \
            'pipx install --python python3.11 "yt-dlp[default]"'
    fi
    if grep -Eiq 'JS runtimes:.*deno[- /]?[0-9]' <<<"$yt_verbose"; then
        pass "yt-dlp Deno runtime" "verbose header reports a Deno JavaScript runtime"
    else
        fail "yt-dlp Deno runtime" "yt-dlp verbose header does not report Deno" \
            'install Deno >= 2.3 and ensure it is on PATH'
    fi
else
    fail "yt-dlp" "not found on PATH" 'pipx install --python python3.11 "yt-dlp[default]"'
    fail "yt-dlp EJS" "cannot inspect runtime without yt-dlp" \
        'pipx install --python python3.11 "yt-dlp[default]"'
    fail "yt-dlp Deno runtime" "cannot inspect runtime without yt-dlp" \
        'install Deno >= 2.3 and ensure it is on PATH'
fi

if pactl info >"$tmp_dir/pactl-info.log" 2>&1; then
    server="$(awk -F': ' '/^Server Name:/ {print $2; exit}' "$tmp_dir/pactl-info.log")"
    pass "sound server" "pactl info answered${server:+ ($server)}"
else
    details="$(tr '\n' ' ' < "$tmp_dir/pactl-info.log" | cut -c1-200)"
    fail "sound server" "pactl info failed: $details" \
        'sudo apt install pipewire-pulse (or pulseaudio), then start the user sound service'
fi

if sinks="$(pactl list short sinks 2>/dev/null)" && [[ -n "$sinks" ]]; then
    first_sink="$(awk 'NR == 1 {print $2}' <<<"$sinks")"
    pass "audio sink" "$first_sink ($(wc -l <<<"$sinks" | tr -d ' ') available)"
else
    fail "audio sink" "no output sinks reported by pactl" \
        'connect/enable an output device and check the user sound service'
fi

if sources="$(pactl list short sources 2>/dev/null)"; then
    non_monitor_sources="$(awk '$2 !~ /\.monitor$/ {print $2}' <<<"$sources")"
    if [[ -n "$non_monitor_sources" ]]; then
        first_source="$(head -n 1 <<<"$non_monitor_sources")"
        source_count="$(wc -l <<<"$non_monitor_sources" | tr -d ' ')"
        pass "audio input source" "$first_source ($source_count non-monitor source(s))"
    else
        fail "audio input source" "no non-monitor source reported by pactl" \
            'connect/enable a microphone and check the user sound service'
    fi
else
    fail "audio input source" "could not query pactl sources" \
        'connect/enable a microphone and check the user sound service'
fi

mem_kib="$(awk '/^MemTotal:/ {print $2}' /proc/meminfo 2>/dev/null || printf '0')"
mem_gib=$((mem_kib / 1048576))
if ((mem_gib < 15)); then
    warn "memory" "${mem_gib} GiB total; recommended at least 15 GiB"
else
    pass "memory" "${mem_gib} GiB total"
fi

disk_kib="$(df -Pk "$repo_root" | awk 'END {print $4}')"
disk_gib=$((disk_kib / 1048576))
if ((disk_gib < 10)); then
    warn "disk space" "${disk_gib} GiB available on repository filesystem; recommended at least 10 GiB"
else
    pass "disk space" "${disk_gib} GiB available on repository filesystem"
fi

if [[ -n "$online_url" ]]; then
    if yt-dlp --simulate -- "$online_url" >"$tmp_dir/online.log" 2>&1; then
        pass "online yt-dlp simulation" "URL extraction succeeded"
    else
        details="$(tr '\n' ' ' < "$tmp_dir/online.log" | cut -c1-240)"
        fail "online yt-dlp simulation" "$details" \
            'check network access and provide a supported public YouTube URL'
    fi
fi

printf '\nMANUAL | microphone/headphones | not run by this script; capture and listen to a test recording:\n'
printf '  arecord -d 5 -f cd /tmp/mic_test.wav\n'
printf '  aplay /tmp/mic_test.wav\n'
printf '\nResult: %d failure(s).\n' "$failures"
if ((failures > 0)); then
    exit 1
fi