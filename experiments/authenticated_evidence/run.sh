#!/usr/bin/env bash
set -euo pipefail
umask 077
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd -- "$here/../.." && pwd -P)
[[ $# == 2 ]] || { echo "usage: run.sh <existing Ptah CMake build> <new output directory>" >&2; exit 2; }
for x in git g++ gdb openssl python3 pkg-config; do command -v "$x" >/dev/null; done
build=$(realpath -e -- "$1")
out=$(realpath -m -- "$2")
[[ "$out" != "$repo" && "$out" != "$repo/"* && ! -e "$out" ]] || { echo "output must be new and outside source checkout" >&2; exit 2; }
p=$(dirname -- "$out"); while [[ ! -d "$p" ]]; do p=$(dirname -- "$p"); done
if git -C "$p" rev-parse --is-inside-work-tree >/dev/null 2>&1; then echo "output must be outside Git worktrees" >&2; exit 2; fi
# Create only the fresh outer private work directory, Python creates the private capture subdir.
mkdir -m 700 -- "$out"
g++ -std=c++20 -Wall -Wextra -Werror -I "$repo/include" "$here/gate.cpp" "$build/libptah_core.a" $(pkg-config --cflags --libs openssl) -o "$out/gate"
python3 -B "$here/test_gate.py" "$out/capture" "$out/gate"
