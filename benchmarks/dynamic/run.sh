#!/usr/bin/env bash
set -euo pipefail
umask 077
ulimit -c 0
here=$(cd "$(dirname "$0")" && pwd)
trace=$(realpath "${1:?pass built ptah-trace}")
test -x "$trace"
export PTAH_WORK
PTAH_WORK=$(mktemp -d "${TMPDIR:-/tmp}/ptah23-XXXXXXXX")
echo "$PTAH_WORK"
mkdir "$PTAH_WORK/repos"
cd "$here"
for item in akheron/jansson:v2.14 json-c/json-c:json-c-0.18-20240915 benhoyt/inih:r58;do
    project=${item%:*}
    repo=${project##*/}
    git -c core.hooksPath=/dev/null clone --quiet --depth 1 --branch "${item#*:}" "https://github.com/$project.git" "$PTAH_WORK/repos/$repo"
    python3 -IB -c 'import sys;sys.path.insert(0,sys.argv[1]);from build import build;build(sys.argv[2])' "$here" "$repo"
    python3 -IB -c 'import sys;sys.path.insert(0,sys.argv[1]);from collect import collect;collect(sys.argv[2])' "$here" "$repo"
done
sha256sum cases.json "$PTAH_WORK"/data/*/{*.trace,*.sha256,inventory.json,coverage.json,reads.json,generated.json} > "$PTAH_WORK/freeze.sha256"
sha256sum --quiet -c "$PTAH_WORK/freeze.sha256"
python3 -IB -c 'import runpy,sys;sys.path.insert(0,sys.argv.pop(1));runpy.run_module("evaluate",run_name="__main__")' "$here" "$trace"
sha256sum --quiet -c "$PTAH_WORK/freeze.sha256"
