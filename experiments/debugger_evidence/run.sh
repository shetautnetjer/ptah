#!/usr/bin/env bash
# Controlled fixture only; do not point this runner at external binaries or live processes.
set -euo pipefail
umask 077
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd -- "$here/../.." && pwd -P)
if [[ $# != 2 ]]; then echo "usage: run.sh <existing Ptah CMake build> <new output directory>" >&2; exit 2; fi
build=$(realpath -e -- "$1")
out=$(realpath -m -- "$2")
# Refuse repository paths so raw capture artifacts cannot be accidentally staged.
if [[ "$out" == "$repo" || "$out" == "$repo/"* ]]; then echo "output must be outside the source checkout" >&2; exit 2; fi
parent=$(dirname -- "$out")
while [[ ! -d "$parent" ]]; do parent=$(dirname -- "$parent"); done
if git -C "$parent" rev-parse --is-inside-work-tree >/dev/null 2>&1; then echo "output must be outside a Git worktree" >&2; exit 2; fi
if [[ -e "$out" ]]; then echo "output directory must not exist" >&2; exit 2; fi
for tool in g++ gdb zword python3; do command -v "$tool" >/dev/null; done
mkdir -m 700 -- "$out"
cp -- "$here/fixture.cpp" "$here/pilot.py" "$out/"
cd -- "$out"
g++ -std=c++20 -g -O0 -fno-pie -no-pie -DLIMIT=255 fixture.cpp -o rev1
g++ -std=c++20 -g -O0 -fno-pie -no-pie -DLIMIT=127 fixture.cpp -o rev2
g++ -std=c++20 -I "$repo/include" "$repo/experiments/reverse_engineering/bind_receipt.cpp" "$build/libptah_core.a" -o bind-receipt
for r in rev1 rev2; do
    zword decompile --store "$out/zstore" --no-debug-info --no-types --detail full --evidence "$out/$r" f3 > "$r.zword.json"
done
python3 -B pilot.py
if command -v analyzeHeadless >/dev/null; then
    mkdir ghproj scripts
    cp -- "$here/PtahDecompile.java" scripts/
    for r in rev1 rev2; do
        timeout 120 analyzeHeadless "$out/ghproj" "fixture_$r" -import "$out/$r" -scriptPath "$out/scripts" -postScript PtahDecompile.java -deleteProject > "$r.ghidra.log" 2>&1
        grep -q PTAH_GHIDRA_START "$r.ghidra.log"
        grep -q PTAH_GHIDRA_END "$r.ghidra.log"
    done
fi
