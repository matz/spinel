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
spinel=$1 cc=$2 copt=$3 jobs=$4 re_obj=$5 platform_obj=$6 platform_libs=$7 members=$8
defs="-DSP_USE_FLOAT32=1"
dir=build/float32
rm -rf $dir && mkdir -p $dir || exit 2
# shellcheck disable=SC2086
# (each member is passed as $1, not spliced in by -I: BSD xargs refuses an -I command over 255 bytes)
if ! printf '%s\n' $members | xargs -P"$jobs" -n1 \
     sh -c "$cc -c $copt $defs -Wno-all -Werror=implicit-function-declaration -Werror=return-type -Werror=incompatible-pointer-types -Werror=int-conversion -Ilib lib/\$1.c -o $dir/\$1.o || exit 255" sh; then
  echo "float32-check: the runtime does not compile under $defs"; exit 1
fi
n=0
for prog in test/float32/*.rb; do
  b=$dir/$(basename "$prog" .rb)
  "$spinel" "$prog" -S > "$b.c" || { echo "float32-check: spinel failed on $prog"; exit 1; }
  # shellcheck disable=SC2086
  $cc $copt $defs -ffp-contract=off -fno-delete-null-pointer-checks -Ilib "$b.c" $dir/*.o $re_obj $platform_obj $platform_libs -lm -lpthread -o "$b" \
    || { echo "float32-check: $prog does not link against the runtime built under $defs"; exit 1; }
  "$b" < /dev/null > "$b.out" || { echo "float32-check: $prog exited with status $?"; exit 1; }
  cmp -s "$b.out" "$prog.expected" || { echo "float32-check: $prog differs from $prog.expected"; exit 1; }
  n=$((n + 1))
done
echo "float32-check: ok ($n programs, $(printf '%s\n' $members | wc -l | tr -d ' ') runtime files under $defs)"
