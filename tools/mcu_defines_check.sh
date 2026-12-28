#!/bin/bash
# The runtime under the bare-metal defines, SP_NO_SLAB and SP_NO_GC_PHASES
# (lib/sp_gc.h). Nothing else builds that configuration: every lib/*.c in
# RT_MEMBERS is compiled with both, test/mcu/alloc_churn.rb is linked
# against those objects, and its output is compared with CRuby's, once as
# it is and once under SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1. A slab entry
# point added without its stand-in in sp_gc.h, or a double that comes back
# into the collector's arithmetic, fails here instead of on the device.
# lib/sp_net.c is compiled once more as for lwIP, whose sockets have no
# SCM_RIGHTS (test/mcu/lwip_sockets.h).
#   tools/mcu_defines_check.sh SPINEL CC "COPT" JOBS "RE_OBJ" "PLATFORM_OBJ" "PLATFORM_LIBS" "RT_MEMBERS"
set -u
. "$(dirname "$0")/lib_test.sh"
spinel=$1 cc=$2 copt=$3 jobs=$4 re_obj=$5 platform_obj=$6 platform_libs=$7 members=$8
defs="-DSP_NO_SLAB -DSP_NO_GC_PHASES"
dir=build/mcu
sp_rt_defines_build mcu-defines-check "$defs" "$dir" "$cc" "$copt" "$jobs" "$members" || exit $?
# shellcheck disable=SC2086
if ! $cc -c $copt $defs -D_GNU_SOURCE= -include test/mcu/lwip_sockets.h -Wno-all -Werror=implicit-function-declaration \
     -Ilib lib/sp_net.c -o $dir/lwip_sockets.obj; then
  echo "mcu-defines-check: lib/sp_net.c does not compile without SCM_RIGHTS"; exit 1
fi
prog=test/mcu/alloc_churn.rb
sp_rt_defines_link mcu-defines-check "$spinel" "$defs" "$dir" "$cc" "$copt" "" \
  "$dir/prog.c" "$dir/prog" "$re_obj" "$platform_obj" "$platform_libs" "$prog" || exit 1
for env in "" "SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1"; do
  # shellcheck disable=SC2086
  if ! env $env $dir/prog | cmp -s - $prog.expected; then
    echo "mcu-defines-check: $prog differs from CRuby${env:+ under $env}"; exit 1
  fi
done
echo "mcu-defines-check: ok ($(printf '%s\n' $members | wc -l | tr -d ' ') runtime files under $defs)"
