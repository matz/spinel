#!/bin/sh
# What compiling an application to C costs (make compile-time-test and
# compile-work-test; see mk/integration.mk).
#
#   compile_time_check.sh fetch DIR REPO REV
#     DIR holds REPO at REV, fetched when it does not
#   compile_time_check.sh time SECONDS NAME COMMAND...
#     COMMAND (a compile to C; -c -o is added) ends within SECONDS of CPU
#   compile_time_check.sh work LIMIT SECONDS NAME COMMAND...
#     COMMAND, run with the counting compiler, takes at most LIMIT units
#
# The outputs stay under build/compile-time, written over by the next run.
out=build/compile-time
mode=$1
shift

# Run a compile under a limit of CPU seconds, its output in $log
compile () {
  secs=$1
  shift
  ( ulimit -t "$secs"; exec "$@" -c -o "$out/$mode.c" ) > "$log" 2>&1
}

# Why a compile that ended with status $1 under $2 CPU seconds failed
why () {
  if [ "$1" -gt 128 ]; then
    echo "ended by SIG$(kill -l $(($1 - 128))); XCPU or KILL is the limit of $2 CPU seconds"
  else
    echo "exited $1"
    tail -3 "$log"
  fi
}

case $mode in
fetch)
  dir=$1 repo=$2 rev=$3
  [ -d "$dir/.git" ] || git init -q "$dir" || exit 1
  [ "$(git -C "$dir" rev-parse -q --verify HEAD 2>/dev/null)" = "$rev" ] && exit 0
  git -C "$dir" fetch -q --depth=1 "$repo" "$rev" && git -C "$dir" checkout -q "$rev" && exit 0
  echo "compile-time: FAIL (could not fetch $repo at $rev)"
  exit 1 ;;
time)
  secs=$1 name=$2
  shift 2
  mkdir -p "$out"
  log=$out/time.log
  compile "$secs" "$@"
  r=$?
  if [ $r -ne 0 ]; then
    echo "compile-time-test: FAIL ($name: $(why $r "$secs"))"
    echo "  SP_TIMING=1 prints the time of each phase: SP_TIMING=1 $* -c -o $out/time.c"
    exit 1
  fi
  echo "compile-time-test: $name compiled within $secs CPU seconds" ;;
work)
  limit=$1 secs=$2 name=$3
  shift 3
  mkdir -p "$out"
  log=$out/work.log
  compile "$secs" "$@"
  r=$?
  units=$(sed -n 's/^spinel-work: //p' "$log")
  if [ $r -ne 0 ] || [ -z "$units" ]; then
    echo "compile-work-test: FAIL ($name: $(why $r "$secs"))"
    exit 1
  fi
  echo "compile-work-test: $name takes $units units (limit $limit)"
  [ "$units" -le "$limit" ] && exit 0
  echo "compile-work-test: FAIL (over the limit; the steps that took the most units:)"
  awk '$1 == "spinel-work-step:" { t[$2] += $3 } END { for (s in t) print "  " t[s], s }' "$log" | sort -rn | head -5
  exit 1 ;;
*)
  echo "usage: $0 fetch|time|work ..." >&2
  exit 2 ;;
esac
