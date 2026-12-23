#!/usr/bin/env bash
# method_table_check.sh -- compile the corpus with --method-table-check and
# count the reads of the static method tables made outside call_target
# (#10866, step 1).
#
#   tools/method_table_check.sh [--list FILE] [-v | -q]
#
# The compiler prints, for each site (a node being inferred or emitted, a
# side and a name):
#   method-table-check: read <family> <pass|-> <file>:<line> <side>:<Class>#<name> <prim> [versioned]
# and, for each answer of call_target that is the table's last definition
# because the record cannot tell (ML_TABLE):
#   method-table-check: table <why> <file>:<line> <side>:<Class>#<name>
# where an answer the record was not asked for (unasked) names where the ask
# comes from as `unasked:<origin>`: row (an implied call's syntax row the plan
# does not answer yet), callback (a builtin's callback), nomatch (an ask at
# another node or operand than a row's), table (a reader that asks for the
# table's answer), siteless, included, othername (a name the node does not
# call) or guard (a mixin's guarded method); the totals count each apart.
# The family is the reader's: call, implied, presence, super, send, lists,
# other, or pass for a read made with no node open; the next field is the
# pass's name for a pass, - otherwise. <file>:<line> is the program's site
# (<synthesized> for a node no source line made, - for none), not the
# compiler's.
#
# Every family is listed in FAIL_FAMILIES (names from the list above): a read
# of the method tables outside call_target fails the run, in whatever family it
# is classed, so a pass or an emitter that needs a method asks the call plan
# (call_target, call_answers, call_attr_target, cplan_implied_target). The
# plan's own reads and the surveys and dispatchers that no call stands behind
# stand in a bracket and are not counted; the `table <why>` lines count the
# answers of call_target that are the table's last definition (ML_TABLE), which
# stay until the plan proves the cell. The run also fails when a program
# compiles without the flag and fails or crashes with it.
#
# A read under a call or a super of a name other than the node's own (a
# super's own, its shadow's or its clone's) is implied only for one of the
# node's own implied calls (its syntax rows and the callbacks of its
# builtin), and call otherwise: a question about another call, or the call's
# method_missing, which any call may reach. A respond_to? that supers is
# presence. A node with no names of its own is implied for a row of a node it
# holds directly (an interpolation's to_s on its part, a case's === on its
# when), for an implied call of the call it is an operand of, and for a row
# of its direct parent where that is no call (the receiver of `a[i] += 1`
# and its [] and []=); it is a call where the name is the host call's own
# (the Range a clamp is given), and other otherwise.
#
# A read under a send, a Method maker or an &:sym is the send family's where
# it asks of the name the node sends or captures. Its own name (`send`,
# `method`) is the call's, as any call's is, and another name counts as
# under any call. A run-time name's arms are calls of their own, each the
# frame of what is asked of it.
#
# --list FILE: the programs to compile, one per line, in place of the corpus
# (test/*.rb, packages/*/test/*.rb, benchmark/*.rb, build/optcarrot-single.rb).
# -v: every reader file:line and pass, not the top 20.
# -q: only what fails and the last line (make gate's leg).
# The last line is `method-table-check: pass (...)` or `method-table-check:
# FAIL (...)`, with the program count, the programs that did not compile and
# the FAIL_FAMILIES' sites, or why the check could not run.
# METHOD_TABLE_CHECK_JOBS: the compile jobs (default: every core).
# METHOD_TABLE_CHECK_TIMEOUT: the time limit each compile runs under,
# build/spinel-timeout by default (none when it is not built), with
# METHOD_TABLE_CHECK_LIMIT seconds of CPU time (default 300). A compile that
# times out only under the flag fails only under the flag.
# METHOD_TABLE_CHECK_HASHES=<file>: also writes, for each program, the line
# `<program> <exit status> <hash of its C> <hash of its output>` to <file>,
# sorted. The C is compiled with --file-prefix-map <root>=/spinel, leaves out
# #line lines, and has the root still left in it and the build of spinel in
# RUBY_DESCRIPTION written as names; the output leaves out the "Wrote" line
# and has the root and the scratch directory written as names. So the same
# program compiled in two trees, or by two builds, hashes the same. The PR
# clerk compares them with the base's: a program whose C changed is built and
# run. Unset, the check writes no C at all, as before.
# METHOD_TABLE_CHECK_NAMES=<identifiers file> with METHOD_TABLE_CHECK_NAMED=<file>
# (and METHOD_TABLE_CHECK_HASHES): also writes `<program> <identifiers>` to the
# second file, sorted, for each program whose C names one of the identifiers
# (one per line in the first file), with the ones it names. The PR clerk gives
# it the runtime functions an item changes in lib/: their C is the same, so
# the hashes alone do not pick the programs that call them.
#
# The counters are summed in awk (doubles), so none wraps.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2
FAIL_FAMILIES="super send lists presence implied call other pass"
# the run's last line when it stops early: why, and its exit status
stop() { echo "method-table-check: FAIL ($2)"; exit "$1"; }
FAMILIES="call implied presence super send lists other pass"
for f in $FAIL_FAMILIES; do
  case " $FAMILIES " in *" $f "*) ;; *) stop 2 "FAIL_FAMILIES names $f, not one of: $FAMILIES" ;; esac
done
LIST=""
VERBOSE=0
QUIET=0
while [ $# -gt 0 ]; do
  case "$1" in
    --list) [ $# -ge 2 ] || stop 2 "--list needs a file"; LIST=$2; shift 2 ;;
    -v) VERBOSE=1; shift ;;
    -q) QUIET=1; shift ;;
    *) stop 2 "unknown argument $1" ;;
  esac
done
# the lists family also keeps its static rule: the method list builders and arms read no table themselves
if [ "$QUIET" = 1 ]; then
  lr=$("$ROOT/tools/lists_readers_check.sh" 2>&1) || { printf "%s\n" "$lr"; stop 1 "tools/lists_readers_check.sh"; }
else
  "$ROOT/tools/lists_readers_check.sh" || stop 1 "tools/lists_readers_check.sh"
fi
# the presence family keeps its static rule too: the readers of respond_to? and method_defined? read no table themselves
if [ "$QUIET" = 1 ]; then
  pr=$("$ROOT/tools/presence_readers_check.sh" 2>&1) || { printf "%s\n" "$pr"; stop 1 "tools/presence_readers_check.sh"; }
else
  "$ROOT/tools/presence_readers_check.sh" || stop 1 "tools/presence_readers_check.sh"
fi
# and the siteless readers: the dispatchers and surveys no call stands behind ask the plan with no site, naming no primitive
if [ "$QUIET" = 1 ]; then
  sr=$("$ROOT/tools/siteless_readers_check.sh" 2>&1) || { printf "%s\n" "$sr"; stop 1 "tools/siteless_readers_check.sh"; }
else
  "$ROOT/tools/siteless_readers_check.sh" || stop 1 "tools/siteless_readers_check.sh"
fi
# and the definers (construction): the passes that put methods in the tables stand inside the check's bracket, and the list is exact
if [ "$QUIET" = 1 ]; then
  cr=$("$ROOT/tools/construction_readers_check.sh" 2>&1) || { printf "%s\n" "$cr"; stop 1 "tools/construction_readers_check.sh"; }
else
  "$ROOT/tools/construction_readers_check.sh" || stop 1 "tools/construction_readers_check.sh"
fi
SP=$ROOT/bin/spinel
if [ -n "$LIST" ] && [ ! -r "$LIST" ]; then stop 2 "cannot read $LIST"; fi
[ -x "$SP" ] || stop 2 "build bin/spinel first"
JOBS=${METHOD_TABLE_CHECK_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
TO=${METHOD_TABLE_CHECK_TIMEOUT:-$ROOT/build/spinel-timeout}
[ -x "$TO" ] || TO=""
LIMIT=${METHOD_TABLE_CHECK_LIMIT:-300}
# optcarrot, packed as the gate packs it (make optcarrot); without its
# checkout there is nothing to pack, and a run without it would pass falsely
if [ -z "$LIST" ] && [ ! -f build/optcarrot-single.rb ]; then
  if [ -f build/optcarrot/tools/pack-for-spinel.rb ] && ruby build/optcarrot/tools/pack-for-spinel.rb > build/optcarrot-single.rb.tmp; then
    mv build/optcarrot-single.rb.tmp build/optcarrot-single.rb
  else
    rm -f build/optcarrot-single.rb.tmp
    stop 2 "build/optcarrot-single.rb is missing and build/optcarrot is not checked out: run make optcarrot"
  fi
fi
OUT=$(mktemp "${TMPDIR:-/tmp}/spinel-method-table-check.XXXXXX") || stop 2 "cannot create output file"
PARTS=$(mktemp -d "${TMPDIR:-/tmp}/spinel-method-table-check-parts.XXXXXX") || {
  rm -f "$OUT"
  stop 2 "cannot create compile directory"
}
# the hash lines' directory (METHOD_TABLE_CHECK_HASHES): one file per program, like the parts
HASHES=${METHOD_TABLE_CHECK_HASHES:-}
HDIR=""
if [ -n "$HASHES" ]; then
  HDIR=$(mktemp -d "${TMPDIR:-/tmp}/spinel-method-table-check-hashes.XXXXXX") || {
    rm -rf "${PARTS:?}"
    rm -f "$OUT"
    stop 2 "cannot create hash directory"
  }
fi
# the programs naming one of METHOD_TABLE_CHECK_NAMES, in a directory of their own (the C is kept with the hashes)
NAMES=${METHOD_TABLE_CHECK_NAMES:-}
NAMED=${METHOD_TABLE_CHECK_NAMED:-}
NDIR=""
if [ -n "$NAMES" ] || [ -n "$NAMED" ]; then
  if [ -z "$NAMES" ] || [ -z "$NAMED" ] || [ -z "$HDIR" ] || [ ! -f "$NAMES" ]; then
    rm -rf "${PARTS:?}"
    if [ -n "$HDIR" ]; then rm -rf "${HDIR:?}"; fi
    rm -f "$OUT"
    stop 2 "METHOD_TABLE_CHECK_NAMES needs METHOD_TABLE_CHECK_NAMED and METHOD_TABLE_CHECK_HASHES, and a file"
  fi
  NDIR="$HDIR/named"
  mkdir "$NDIR" || stop 2 "cannot create the named directory"
fi
# one file per program: the parallel jobs' lines must not interleave. The
# paths go NUL-delimited, so a quote or a space in one stays in it.
{ if [ -n "$LIST" ]; then cat "$LIST"
  else
    for p in test/*.rb benchmark/*.rb packages/*/test/*.rb build/optcarrot-single.rb; do
      if [ -f "$p" ]; then echo "$p"; fi
    done
  fi; } |
  while IFS= read -r path || [ -n "$path" ]; do
    if [ -n "$path" ]; then printf '%s\0' "$path"; fi
  done |
  xargs -0 -P "$JOBS" -n 8 sh -c '
    sp=$1 T=$3 L=$4 H=$5 R=$6 NI=$7 ND=$8
    dir=$(mktemp -d "$2/batch.XXXXXX") || exit 1
    shift 8
    # cksum as one word: its sum and length
    sum() { cksum | awk "{ print \$1 \"-\" \$2 }"; }
    # Share the shell, not the timeout or the diagnostics, across programs.
    lim() { if [ -n "$T" ]; then "$T" "$L" "$@"; else "$@"; fi; }
    n=0
    for path do
      n=$((n+1))
      # a promote_*.rb test is a program of --int-overflow=promote (make test runs it in that mode alone)
      mode=--int-overflow=raise
      case $path in test/promote_*.rb) mode=--int-overflow=promote ;; esac
      if [ -n "$H" ]; then
        # the source paths written into the C (a required file, __FILE__) begin with the same name in every tree
        c="$dir/c.$n.c"
        out=$(lim "$sp" -c --no-line-map "$mode" --method-table-check --file-prefix-map "$R=/spinel" "$path" -o "$c" 2>&1); rc=$?
        # a warning site keeps its unmapped path, and RUBY_DESCRIPTION holds the build of spinel
        if [ -f "$c" ]; then
          hc=$(grep -v "^#line " "$c" | sed -e "s#$R/#/spinel/#g" -e "s/([0-9.]*+[0-9]* revision [0-9a-f]*)/(revision)/g" | sum)
        else hc=none; fi
        ho=$(printf "%s\n" "$out" | grep -v "^Wrote " | sed -e "s#$R/#ROOT/#g" -e "s#$dir/#DIR/#g" | sum)
        printf "%s %s %s %s\n" "$path" "$rc" "$hc" "$ho" > "$H/${dir##*/}.$n" || exit 1
        if [ -n "$ND" ] && [ -f "$c" ]; then
          nm=$(grep -owFf "$NI" "$c" | LC_ALL=C sort -u | tr "\n" " ")
          if [ -n "$nm" ]; then printf "%s %s\n" "$path" "${nm% }" > "$ND/${dir##*/}.$n" || exit 1; fi
        fi
        rm -f "$c"
      else
        out=$(lim "$sp" -c --no-line-map "$mode" --method-table-check "$path" -o /dev/null 2>&1); rc=$?
      fi
      # A timeout is a slow program, not evidence that the flag broke it.
      status=ok
      if [ "$rc" -ne 0 ]; then
        if [ "$rc" -ne 124 ] && lim "$sp" -c --no-line-map "$mode" "$path" -o /dev/null >/dev/null 2>&1; then
          status="method-table-check-flag-exit: $rc"
        else
          status="method-table-check-exit: $rc"
        fi
      fi
      printf "%s\n" "$path" "$status" "$out" > "$dir/$n" || exit 1
    done
  ' _ "$SP" "$PARTS" "$TO" "$LIMIT" "$HDIR" "$ROOT" "$NAMES" "$NDIR"
if [ $? -ne 0 ]; then
  rm -rf "${PARTS:?}"
  if [ -n "$HDIR" ]; then rm -rf "${HDIR:?}"; fi
  rm -f "$OUT"
  stop 2 "a compile job could not run"
fi
if [ -n "$NDIR" ]; then
  find "$NDIR" -type f -exec cat {} + | LC_ALL=C sort > "$NAMED" || {
    rm -rf "${PARTS:?}" "${HDIR:?}"
    rm -f "$OUT"
    stop 2 "could not write $NAMED"
  }
  rm -rf "${NDIR:?}"
fi
if [ -n "$HDIR" ]; then
  find "$HDIR" -type f -exec cat {} + | LC_ALL=C sort > "$HASHES" || {
    rm -rf "${PARTS:?}" "${HDIR:?}"
    rm -f "$OUT"
    stop 2 "could not write $HASHES"
  }
  rm -rf "${HDIR:?}"
fi
# Prefix diagnostics in bulk instead of starting grep and awk per program.
find "$PARTS" -type f -exec awk '
  FNR == 1 { path = $0; next }
  FNR == 2 { if ($0 != "ok") print path ": " $0; next }
  /^method-table-check:/ { print path ": " $0 }
' {} + > "$OUT" || {
  rm -rf "${PARTS:?}"
  rm -f "$OUT"
  stop 2 "could not collect compile results"
}
PROGS=$(find "$PARTS" -type f | wc -l | tr -d ' ')
rm -rf "${PARTS:?}"
# a read line: <program>: method-table-check: read <family> <pass|-> <file>:<line> <side>:<Class>#<name> <prim> [versioned]
# $4 the family, $5 the pass, $6 the program position
awk -v verbose="$VERBOSE" -v quiet="$QUIET" -v progs="$PROGS" -v fail="$FAIL_FAMILIES" '
  / method-table-check: read / {
    f = $4; sites[f]++; total++
    # the program and position of each site of a failing family, so a failure names where it is
    if (index(" " fail " ", " " f " ")) { k = $1; sub(/:$/, "", k); at[f " " k " " $6]++ }
    ver = $NF == "versioned"
    if (ver) vers[f]++
    prim[$(NF - (ver ? 1 : 0))]++
    if (f == "pass") phase[$5]++
    else { sub(/^.*\/bin\/\.\.\//, "", $6); where[$6]++ }
    next
  }
  / method-table-check: table / { why[$4]++; tables++; next }
  / method-table-check: unbalanced bracket in / { unbal++; next }
  / method-table-check-exit: / { failed++; k = $1; sub(/:$/, "", k); nocomp[k] = $NF; next }
  / method-table-check-flag-exit: / { flagfail++; k = $1; sub(/:$/, "", k); flagged[k] = $NF; next }
  END {
    split("call implied presence super send lists other pass", order, " ")
    if (!quiet) {
      printf "method-table-check: %.0f sites, %.0f answers of the table\n", total, tables
      for (i = 1; i <= 8; i++) {
        f = order[i]
        printf "method-table-check:   %-8s %.0f sites, %.0f versioned\n", f, sites[f], vers[f]
      }
      printf "method-table-check: table answers by why:"
      for (w in why) printf " %s %.0f", w, why[w]
      printf "\n"
      printf "method-table-check: primitives (sites):"
      for (p in prim) printf " %s %.0f", p, prim[p]
      printf "\n"
    }
    if (!quiet) printf "method-table-check: %.0f programs did not compile, %.0f fail only under the flag\n", failed, flagfail
    for (p in flagged) printf "method-table-check: fails only under the flag (exit %s): %s\n", flagged[p], p
    cmd = "sort -k2,2nr | head -n " (verbose ? 1000000 : 20)
    if (!quiet) {
      printf "method-table-check: sites by program position (file:line)\n"; fflush()
      for (w in where) printf "%s %.0f\n", w, where[w] | cmd
      close(cmd)
      printf "method-table-check: passes (sites)\n"; fflush()
      for (p in phase) printf "%s %.0f\n", p, phase[p] | cmd
      close(cmd)
    }
    bad = flagfail > 0
    if (unbal > 0) { printf "method-table-check: %.0f passes left a bracket open or closed one too often\n", unbal; bad = 1 }
    shown = 0
    for (k in nocomp) if (shown++ < 20) printf "method-table-check: did not compile (exit %s): %s\n", nocomp[k], k
    nf = split(fail, fl, " ")
    counts = ""
    for (i = 1; i <= nf; i++) {
      if (sites[fl[i]] > 0) { printf "method-table-check: family %s still has %.0f sites\n", fl[i], sites[fl[i]]; bad = 1 }
      if (sites[fl[i]] > 0) {
        shown = 0
        for (a in at) {
          split(a, ap, " ")
          if (ap[1] == fl[i] && shown++ < 20) printf "method-table-check:   %s site in %s at %s\n", ap[1], ap[2], ap[3]
        }
      }
      counts = counts sprintf("%s%s %.0f", i > 1 ? ", " : "", fl[i], sites[fl[i]])
    }
    printf "method-table-check: %s (%.0f programs, %.0f did not compile; %s sites; %.0f fail only under the flag)\n", bad ? "FAIL" : "pass", progs, failed, counts, flagfail
    exit bad
  }' "$OUT"
rc=$?
rm -f "$OUT"
exit $rc
