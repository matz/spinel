#!/bin/bash
# The runtime with a Float as a C float, SP_USE_FLOAT32 (lib/sp_types.h).
# Nothing else builds that configuration: every lib/*.c in RT_MEMBERS is
# compiled with it, each test/float32/*.rb is linked against those objects,
# and its output is compared with its .expected, which holds the
# single-precision answers (they differ from CRuby's: the tests are marked
# `# spinel: not-cruby`). A double that comes back where a Float is read
# or stored, such as an 8-byte read of a float's bits, fails here instead
# of on a target with a single-precision FPU.
#   tools/float32_check.sh SPINEL CC "COPT" JOBS "RE_OBJ" "PLATFORM_OBJ" "PLATFORM_LIBS" "RT_MEMBERS"
set -u
. "$(dirname "$0")/lib_test.sh"
spinel=$1 cc=$2 copt=$3 jobs=$4 re_obj=$5 platform_obj=$6 platform_libs=$7 members=$8
defs="-DSP_USE_FLOAT32=1"
dir=build/float32
sp_rt_defines_build float32-check "$defs" "$dir" "$cc" "$copt" "$jobs" "$members" || exit $?
n=0
for prog in test/float32/*.rb; do
  b=$dir/$(basename "$prog" .rb)
  sp_rt_defines_link float32-check "$spinel" "$defs" "$dir" "$cc" "$copt" \
    "-ffp-contract=off -fno-delete-null-pointer-checks" \
    "$b.c" "$b" "$re_obj" "$platform_obj" "$platform_libs" "$prog" || exit 1
  "$b" < /dev/null > "$b.out" || { echo "float32-check: $prog exited with status $?"; exit 1; }
  cmp -s "$b.out" "$prog.expected" || { echo "float32-check: $prog differs from $prog.expected"; exit 1; }
  n=$((n + 1))
done
echo "float32-check: ok ($n programs, $(printf '%s\n' $members | wc -l | tr -d ' ') runtime files under $defs)"
