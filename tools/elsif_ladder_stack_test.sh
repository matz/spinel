#!/bin/sh
# A long elsif ladder nests one level per arm in the tree, and ied_walk
# walks it with its own stack on the heap: test/elsif_ladder_flat_deep.rb
# (260 arms per ladder) compiles under a 3 MiB stack. The compile needs
# about 2.3 MiB on Linux aarch64 (gcc 14) and 1.8 MiB on macOS arm64, set by
# other walks that recurse per level, and 4 MiB when ied_walk recursed.
# Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
src=test/elsif_ladder_flat_deep.rb
mkdir -p build
tmp=$(mktemp -d build/elsif-ladder-stack.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

if ! (ulimit -s 3072 && exec "$SPINEL" "$src" -c -o "$tmp/out.c") > "$tmp/out.log" 2>&1; then
  tail -5 "$tmp/out.log"
  echo "elsif-ladder-stack-test: FAIL ($src did not compile with a 3072 KiB stack)"
  exit 1
fi
[ -s "$tmp/out.c" ] || { echo "elsif-ladder-stack-test: FAIL (no C written)"; exit 1; }
echo "elsif-ladder-stack-test: pass"
