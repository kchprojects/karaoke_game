#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

clang-format-15 --dry-run --Werror \
    $(find libs apps tests -type f \( -name '*.cpp' -o -name '*.hpp' \) -print)
run-clang-tidy-15 -p build/clang-debug '.*[/\\](libs|apps|tests)/.*'