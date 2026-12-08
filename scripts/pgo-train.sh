#!/bin/sh
# pgo-train.sh -- the training run for `make pgo`.
#
# Runs an instrumented compiler over inputs this repository ships: a
# synthetic scale program (test/scale/gen.sh) and every 60th program of
# test/*.rb. Only the frontend runs (-c writes C and stops), which is the part
# of the compiler worth tuning. A program that fails to compile is skipped:
# the run exists to produce profile data, not to test.
#
# Usage: scripts/pgo-train.sh path/to/instrumented/spinel
#   PGO_SCALE=K  size of the synthetic program (default 200)
set -u
spinel="${1:?usage: pgo-train.sh spinel}"
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
sh test/scale/gen.sh "${PGO_SCALE:-200}" > "$tmp/scale.rb"
"$spinel" -c "$tmp/scale.rb" -o "$tmp/scale.c" >/dev/null 2>&1 || true
for f in $(ls test/*.rb | awk 'NR % 60 == 0'); do
  "$spinel" -c "$f" -o "$tmp/t.c" >/dev/null 2>&1 || true
done
