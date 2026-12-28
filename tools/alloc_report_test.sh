#!/bin/sh
# Allocation report and SIGUSR1 live-dump test suite (`make alloc-report-test`).

set -u

SPINEL="${SPINEL:-bin/spinel}"
CC="${CC:-cc}"
CFLAGS="${CFLAGS:-}"
SP_RT_LIB="${SP_RT_LIB:-lib/libspinel_rt.a}"
LDFLAGS="${LDFLAGS:-}"
PLATFORM_LIBS="${PLATFORM_LIBS:-}"
GC_FLAGS="${GC_FLAGS:-}"

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-alloc.XXXXXX") || exit 1
bg_pid=
cleanup() {
  [ -n "$bg_pid" ] && { kill -9 "$bg_pid" 2>/dev/null || :; wait "$bg_pid" 2>/dev/null || :; }
  rm -rf "$tmp"
}
trap 'cleanup' EXIT
trap 'cleanup; trap - EXIT; exit 130' INT
trap 'cleanup; trap - EXIT; exit 143' TERM

ok=1
"$SPINEL" test/alloc-report/sites.rb -o "$tmp/sites" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile)"; exit 1; }
SPINEL_ALLOC_REPORT="$tmp/t.folded" "$tmp/sites" > "$tmp/t.out" 2>&1
grep -q '^done$' "$tmp/t.out" || { echo "alloc-report-test: FAIL (program output)"; ok=0; }
grep -qE '^alloc;[A-Za-z(][^;]* [0-9]+$' "$tmp/t.folded" || { echo "alloc-report-test: FAIL (no per-type alloc line)"; sed -n 1,5p "$tmp/t.folded"; ok=0; }
grep -qE '^# bytes ' "$tmp/t.folded" || { echo "alloc-report-test: FAIL (no bytes line)"; ok=0; }

SPINEL_ALLOC_REPORT="$tmp/s.folded" SPINEL_ALLOC_SITES=1 "$tmp/sites" > "$tmp/s.out" 2>&1
grep -q '^done$' "$tmp/s.out" || { echo "alloc-report-test: FAIL (program output with sites)"; ok=0; }
if grep -qE '^alloc;.+;[A-Za-z(][^;]* [0-9]+$' "$tmp/s.folded"; then
  :
else
  grep -qE '^alloc;[A-Za-z(][^;]* [0-9]+$' "$tmp/s.folded" || { echo "alloc-report-test: FAIL (sites run produced neither shape)"; sed -n 1,5p "$tmp/s.folded"; ok=0; }
fi
grep -qE '^alloc;[^;]*String [0-9]+$' "$tmp/t.folded" || { echo "alloc-report-test: FAIL (no String line without sites)"; ok=0; }
grep -qE '^# bytes .*String [0-9]+$' "$tmp/t.folded" || { echo "alloc-report-test: FAIL (no String bytes line)"; ok=0; }
if grep -qE '^alloc;.+;[A-Za-z(][^;]* [0-9]+$' "$tmp/s.folded"; then
  grep -qE '^alloc;.+;String [0-9]+$' "$tmp/s.folded" || { echo "alloc-report-test: FAIL (String has no site while other types do)"; grep String "$tmp/s.folded" | head -n 2; ok=0; }
fi

if [ "$(uname -s)" = Linux ]; then
  "$SPINEL" test/alloc-report/site_names.rb --profile -o "$tmp/sn" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile site_names --profile)"; exit 1; }
  SPINEL_ALLOC_REPORT="$tmp/sn.folded" SPINEL_ALLOC_SITES=1 "$tmp/sn" > "$tmp/sn.out" 2>&1
  grep -q '^700$' "$tmp/sn.out" || { echo "alloc-report-test: FAIL (site_names output)"; ok=0; }
  grep -qE '^alloc;Tree#walk;String [0-9]+$' "$tmp/sn.folded" || { echo "alloc-report-test: FAIL (a --profile site was not named by its Ruby method)"; sed -n 1,8p "$tmp/sn.folded"; ok=0; }
  ! grep -qE '^(alloc;|# bytes )[^;]*\(\+0x' "$tmp/sn.folded" || { echo "alloc-report-test: FAIL (an unstripped binary still reported a raw address)"; grep -E '\(\+0x' "$tmp/sn.folded" | head -n 3; ok=0; }
  mv "$tmp/sn.symbols.json" "$tmp/sn.map"
  SPINEL_ALLOC_REPORT="$tmp/snc.folded" SPINEL_ALLOC_SITES=1 "$tmp/sn" >/dev/null 2>&1
  grep -qE '^alloc;sp_Tree_walk[^;]*;String [0-9]+$' "$tmp/snc.folded" || { echo "alloc-report-test: FAIL (without the symbol map a site was not named by its C function)"; sed -n 1,8p "$tmp/snc.folded"; ok=0; }
  if command -v strip >/dev/null 2>&1; then
    if cp "$tmp/sn" "$tmp/sns" && strip "$tmp/sns"; then
      SPINEL_ALLOC_REPORT="$tmp/sns.folded" SPINEL_ALLOC_SITES=1 "$tmp/sns" > "$tmp/sns.out" 2>&1
      grep -q '^700$' "$tmp/sns.out" && grep -qE '^alloc;.+;String [0-9]+$' "$tmp/sns.folded" || { echo "alloc-report-test: FAIL (a stripped binary lost its site rows)"; sed -n 1,5p "$tmp/sns.folded"; ok=0; }
    else
      echo "alloc-report-test: FAIL (could not make the stripped copy)"; ok=0
    fi
  fi
fi

"$SPINEL" test/alloc-report/straight_append.rb -o "$tmp/sa" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile straight_append)"; exit 1; }
SPINEL_ALLOC_REPORT="$tmp/sa.folded" "$tmp/sa" > "$tmp/sa.out" 2>&1
grep -q '^960$' "$tmp/sa.out" || { echo "alloc-report-test: FAIL (straight_append wrong length)"; ok=0; }
awk '/^# bytes .*String /{n=$NF} END{ if (n == "" || n+0 > 5000) exit 1 }' "$tmp/sa.folded" || { echo "alloc-report-test: FAIL (straight-line appends allocate a multiple of the result: quadratic is back)"; grep String "$tmp/sa.folded"; ok=0; }
grep -q '^alloc;(unattributed) ' "$tmp/s.folded" && { echo "alloc-report-test: FAIL (the stats table saturated on a normal run)"; ok=0; }

eval "$CC $CFLAGS -DSP_ALLOC_STATS=2 -Ilib -c lib/sp_alloc.c -o \"\$tmp/sm.o\"" 2>/dev/null || { echo "alloc-report-test: FAIL (compile small-table sp_alloc)"; exit 1; }
cp "$SP_RT_LIB" "$tmp/sm.a" && ar d "$tmp/sm.a" sp_alloc.o 2>/dev/null && ar r "$tmp/sm.a" "$tmp/sm.o" 2>/dev/null
"$SPINEL" test/alloc-report/sites.rb -c --no-line-map -o "$tmp/sm.c" >/dev/null 2>&1
eval "$CC $CFLAGS -Ilib \"\$tmp/sm.c\" \"\$tmp/sm.a\" $LDFLAGS $PLATFORM_LIBS -lm $GC_FLAGS -o \"\$tmp/sm\"" 2>/dev/null || { echo "alloc-report-test: FAIL (link small-table binary)"; exit 1; }
SPINEL_ALLOC_REPORT="$tmp/sm.folded" SPINEL_ALLOC_SITES=1 "$tmp/sm" >/dev/null 2>&1
grep -q '^alloc;(unattributed) ' "$tmp/sm.folded" || { echo "alloc-report-test: FAIL (a saturated table said nothing about it)"; sed -n 1,8p "$tmp/sm.folded"; ok=0; }
grep -q '^# note the stats table' "$tmp/sm.folded" || { echo "alloc-report-test: FAIL (no note explaining the saturated run)"; ok=0; }
sat=$(awk '/;\(no-scan\) /{print $NF}' "$tmp/sm.folded" | head -n 1)
full=$(awk '/;\(no-scan\) /{print $NF}' "$tmp/s.folded" | grep -x "$sat" | head -n 1)
[ -n "$sat" ] && [ "$full" = "$sat" ] || { echo "alloc-report-test: FAIL (a saturated run changed a surviving row: $sat is no count of the full run's)"; awk '/;\(no-scan\) /{print $NF}' "$tmp/s.folded"; ok=0; }

waitfor() {
  _n=0
  while [ "$_n" -lt 100 ]; do
    eval "$2" && return 0
    kill -0 "$1" 2>/dev/null || return 1
    sleep 0.1
    _n=$((_n + 1))
  done
  return 1
}
strings_in() { awk '/^alloc;.*String /{print $NF; exit}' "$1" 2>/dev/null; }

"$SPINEL" test/alloc-report/signal_dump.rb -o "$tmp/sig" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile signal_dump)"; exit 1; }
SPINEL_ALLOC_REPORT="$tmp/sig.folded" "$tmp/sig" > "$tmp/sig.out" 2>&1 &
bg_pid=$!
if waitfor "$bg_pid" 'grep -q ready "$tmp/sig.out" 2>/dev/null'; then
  kill -USR1 "$bg_pid" 2>/dev/null
  waitfor "$bg_pid" '[ -n "$(strings_in "$tmp/sig.folded")" ]'
  kill -0 "$bg_pid" 2>/dev/null || { echo "alloc-report-test: FAIL (the signal ended the program instead of dumping)"; ok=0; }
  first=$(strings_in "$tmp/sig.folded")
  [ -n "$first" ] || { echo "alloc-report-test: FAIL (no report from a running program)"; ok=0; }
  kill -USR1 "$bg_pid" 2>/dev/null
  waitfor "$bg_pid" '[ "$(strings_in "$tmp/sig.folded")" -gt "${first:-0}" ] 2>/dev/null'
  second=$(strings_in "$tmp/sig.folded")
  [ -n "$second" ] && [ "$second" -gt "${first:-0}" ] || { echo "alloc-report-test: FAIL (the second signal did not re-dump a later table: $first then $second)"; ok=0; }
else
  echo "alloc-report-test: FAIL (signal_dump did not start within 10s)"; ok=0
fi
kill -9 "$bg_pid" 2>/dev/null || :; wait "$bg_pid" 2>/dev/null || :; bg_pid=

"$SPINEL" test/alloc-report/signal_dump_idle.rb -o "$tmp/idle" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile signal_dump_idle)"; exit 1; }
SPINEL_ALLOC_REPORT="$tmp/idle.folded" "$tmp/idle" > "$tmp/idle.out" 2>&1 &
bg_pid=$!
if waitfor "$bg_pid" '[ -s "$tmp/idle.out" ]'; then
  kill -USR1 "$bg_pid" 2>/dev/null
  waitfor "$bg_pid" 'grep -qE "^alloc;.*String [0-9]+$" "$tmp/idle.folded" 2>/dev/null'
  kill -0 "$bg_pid" 2>/dev/null || { echo "alloc-report-test: FAIL (the signal ended the idle program)"; ok=0; }
  grep -qE '^alloc;.*String [0-9]+$' "$tmp/idle.folded" 2>/dev/null || { echo "alloc-report-test: FAIL (an idle program did not report when signalled: the dump is waiting for an allocation that will never come)"; ok=0; }
else
  echo "alloc-report-test: FAIL (signal_dump_idle did not start within 10s)"; ok=0
fi
kill -9 "$bg_pid" 2>/dev/null || :; wait "$bg_pid" 2>/dev/null || :; bg_pid=

if [ "$ok" -eq 1 ]; then echo "alloc-report-test: pass"; else exit 1; fi
