#!/bin/sh
# A long elsif ladder nests one level per arm in the tree, and ied_walk
# walks it with its own stack on the heap: test/elsif_ladder_flat_deep.rb
# (260 arms per ladder) compiles under a 3 MiB stack. The compile needs
# about 2.3 MiB on Linux aarch64 (gcc 14) and 1.8 MiB on macOS arm64, set by
# other walks that recurse per level, and 4 MiB when ied_walk recursed.
# Run from the Spinel root.
set -eu
. "$(dirname "$0")/lib_test.sh"
SPINEL=${SPINEL:-bin/spinel}
src=test/elsif_ladder_flat_deep.rb
sp_mktemp_dir tmp elsif-ladder-stack build

sp_stack_compile elsif-ladder-stack-test 3072 "$src" "$tmp/out.c" "$tmp/out.log" \
  "$src did not compile with a 3072 KiB stack"
echo "elsif-ladder-stack-test: pass"
