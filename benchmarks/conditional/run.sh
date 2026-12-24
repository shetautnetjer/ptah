#!/usr/bin/env bash
# Run from a trusted source checkout. The only accepted upstream suite is PTAH-23.
set -euo pipefail
umask 077
here=$(cd "$(dirname "$0")" && pwd)
: "${PTAH_WORK:?point to a completed private PTAH-23 run}"
: "${BOROS_ROOT:?directory containing the Boros package}"
: "${BOROS_PYTHON:?path to the Boros environment Python}"
: "${SDK_EXPORT:?absolute path to installed adi-cog-checkpoint}"
prefix=$(realpath "${1:?installed Ptah prefix}")
dest=$(realpath -m "${2:?new output directory}")
mkdir "$dest"
export PTAH_WORK
PTAH_WORK=$(realpath "$PTAH_WORK")
(cd "$here/../dynamic" && sha256sum --quiet -c "$PTAH_WORK/freeze.sha256")
cd "$dest"
g++ -std=c++20 -Wall -Wextra -Werror -O2 -I"$prefix/include" "$here/impact.cpp" "$prefix/lib/libptah_core.a" -pthread -o impact
# Check the native boundary before collecting any new observations.
if printf '1 x M invalid absent\n' | ./impact >reject.log 2>&1; then exit 1; fi
test "$(printf '1 x X absent v%064d\n' 0 | ./impact)" = '0 0 0 1 0'
python3 -B "$here/probe.py" baseline baseline
sha256sum "$here"/*.py "$here/observe.c" "$here/impact.cpp" impact baseline/inputs.json > inputs.sha256
python3 -B "$here/probe.py" replay baseline
sha256sum --quiet -c inputs.sha256
for name in model repeat; do
    PYTHONPATH="$BOROS_ROOT" "$BOROS_PYTHON" -B "$here/policy.py" baseline impact "$name"
done
diff -qr model repeat
python3 -B "$here/audit.py" baseline model repeat verified "$SDK_EXPORT" "$prefix/bin/ptah"
sha256sum --quiet -c inputs.sha256
sha256sum inputs.sha256 baseline/oracle.json model/*/* model/results.json repeat/*/* repeat/results.json verified/* > checkpoint.sha256
sha256sum --quiet -c checkpoint.sha256
echo VERIFIED
