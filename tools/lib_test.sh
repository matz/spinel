# Shared POSIX sh helpers for Spinel test and audit scripts under tools/.
# Source with: . "$(dirname "$0")/lib_test.sh" (or . "$ROOT/tools/lib_test.sh")

# Print logical CPU count (validated positive integer, fallback 4).
# Probes `nproc` first so Linux CPU affinity / cgroup quotas are respected.
sp_nproc() {
  for _sp_cmd in "nproc" "getconf _NPROCESSORS_ONLN" "sysctl -n hw.ncpu"; do
    # shellcheck disable=SC2086
    _sp_n=$($_sp_cmd 2>/dev/null || true)
    case "$_sp_n" in
      ''|*[!0-9]*) ;;
      *)
        if [ "$_sp_n" -ge 1 ]; then
          printf '%s\n' "$_sp_n"
          return 0
        fi
        ;;
    esac
  done
  printf '4\n'
}

# Create a temporary directory under ${TMPDIR:-/tmp} (or under a given parent
# dir when $3 is supplied), assign its absolute path to the variable named by
# $1, and install single-use signal-safe EXIT/HUP/INT/TERM cleanup traps.
sp_mktemp_dir() {
  _sp_var=$1
  _sp_prefix=$2
  if [ $# -ge 3 ] && [ -n "$3" ]; then
    mkdir -p -- "$3" || return 1
    _sp_base=$(CDPATH= cd -- "$3" && pwd) || return 1
  else
    _sp_base=${TMPDIR:-/tmp}
  fi
  _sp_base=${_sp_base%/}
  _sp_tmp=$(mktemp -d "${_sp_base}/${_sp_prefix}.XXXXXX") || return 1
  eval "$_sp_var=\$_sp_tmp"
  trap 'rm -rf "$_sp_tmp"' EXIT
  trap 'rm -rf "$_sp_tmp"; trap - EXIT; exit 129' HUP
  trap 'rm -rf "$_sp_tmp"; trap - EXIT; exit 130' INT
  trap 'rm -rf "$_sp_tmp"; trap - EXIT; exit 143' TERM
}

# Compile every lib/<member>.c in $7 under preprocessor defines $2 into $3 in
# parallel ($6 jobs). Used by float32_check.sh and mcu_defines_check.sh.
sp_rt_defines_build() {
  _sp_label=$1 _sp_defs=$2 _sp_dir=$3 _sp_cc=$4 _sp_copt=$5 _sp_jobs=$6 _sp_members=$7
  rm -rf "$_sp_dir" && mkdir -p "$_sp_dir" || return 2
  # Pass each member as $1 rather than xargs -I (BSD xargs rejects >255-byte -I commands).
  # shellcheck disable=SC2086
  if ! printf '%s\n' $_sp_members | xargs -P"$_sp_jobs" -n1 \
       sh -c "$_sp_cc -c $_sp_copt $_sp_defs -Wno-all -Werror=implicit-function-declaration -Werror=return-type -Werror=incompatible-pointer-types -Werror=int-conversion -Ilib lib/\$1.c -o $_sp_dir/\$1.o || exit 255" sh; then
    echo "${_sp_label}: the runtime does not compile under $_sp_defs"
    return 1
  fi
}

# Compile a Ruby program ($13) with $2 ($spinel -S) and link against the
# runtime objects in $4 built under $3 ($defs).
sp_rt_defines_link() {
  _sp_label=$1 _sp_spinel=$2 _sp_defs=$3 _sp_dir=$4 _sp_cc=$5 _sp_copt=$6 _sp_extra=$7
  _sp_cfile=$8 _sp_outbin=$9 _sp_re_obj=${10} _sp_plat_obj=${11} _sp_plat_libs=${12} _sp_prog=${13}
  "$_sp_spinel" "$_sp_prog" -S > "$_sp_cfile" || { echo "${_sp_label}: spinel failed on $_sp_prog"; return 1; }
  # shellcheck disable=SC2086
  $_sp_cc $_sp_copt $_sp_defs $_sp_extra -Ilib "$_sp_cfile" "$_sp_dir"/*.o $_sp_re_obj $_sp_plat_obj $_sp_plat_libs -lm -lpthread -o "$_sp_outbin" || {
    echo "${_sp_label}: $_sp_prog does not link against the runtime built under $_sp_defs"
    return 1
  }
}

# Compile $3 to C ($4) using ambient $SPINEL under a ulimit -s of $2 KiB,
# logging to $5. On failure prints the last 5 lines of $5 and "$1: FAIL ($6)".
sp_stack_compile() {
  _sp_label=$1 _sp_kb=$2 _sp_src=$3 _sp_outc=$4 _sp_log=$5 _sp_desc=$6 _sp_empty=${7:-no C written}
  if ! (ulimit -s "$_sp_kb" && exec "$SPINEL" "$_sp_src" -c -o "$_sp_outc") > "$_sp_log" 2>&1; then
    tail -n 5 "$_sp_log"
    echo "${_sp_label}: FAIL ($_sp_desc)"
    return 1
  fi
  [ -s "$_sp_outc" ] || { echo "${_sp_label}: FAIL ($_sp_empty)"; return 1; }
}

# Audit the bodies of whitespace-separated file:function pairs ($2) for any
# line matching extended regex $3. Prints "$1: file:func:line: text" on hits
# or missing functions/files and returns 1 if any failed.
sp_check_c_funcs() {
  _sp_label=$1 _sp_funcs=$2 _sp_pat=$3
  _sp_bad=0
  for _sp_ent in $_sp_funcs; do
    _sp_f=${_sp_ent%%:*}
    _sp_fn=${_sp_ent##*:}
    if [ ! -f "$_sp_f" ]; then
      echo "${_sp_label}: $_sp_f: no such file"
      _sp_bad=1
      continue
    fi
    _sp_rc=0
    _sp_out=$(awk -v fn="$_sp_fn" '
      !inb && $0 ~ "^(static )?[a-zA-Z].*[ *]" fn "[(]" && $0 !~ /;$/ { inb = 1 }
      inb { printf "%d: %s\n", NR, $0 }
      inb && /^}/ { inb = 0; found = 1 }
      END { if (!found) print "0: function not found" }' "$_sp_f" | grep -E -- "$_sp_pat|function not found") || _sp_rc=$?
    if [ "$_sp_rc" -gt 1 ]; then
      echo "${_sp_label}: $_sp_f:$_sp_fn: grep failed (exit $_sp_rc)"
      _sp_bad=1
    elif [ -n "$_sp_out" ]; then
      printf '%s\n' "$_sp_out" | while IFS= read -r _sp_l; do
        echo "${_sp_label}: $_sp_f:$_sp_fn:$_sp_l"
      done
      _sp_bad=1
    fi
  done
  return "$_sp_bad"
}
