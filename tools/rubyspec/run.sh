#!/bin/bash
# run.sh -- classify extracted ruby/spec examples against spinel.
#
# Usage: [REF_RUBY=~/.rbenv/versions/4.0.7/bin/ruby] tools/rubyspec/run.sh EXTRACTED_DIR [RESULTS_TSV]
#
# Per example: compile with spinel, run, and classify:
#   PASS         compiled, ran, MSPEC-DONE fail=0
#   FAIL         compiled, ran, some expectation failed
#   REJECT       spinel refused to compile (diagnostic recorded + clustered)
#   ERROR        compiled but crashed / timed out / no MSPEC-DONE line
#   HARNESS-SKEW CRuby itself does not pass the extracted program -- the
#                extraction changed meaning; excluded from spinel's score.
#
# Output: one TSV row per example + a summary + the reject-reason ranking,
# which is the "what to implement next" list this harness exists to produce.
#
# Environment knobs:
#   RUBYSPEC_ONLY=<file>  only run the examples named in <file> (one basename
#                         per line, no .rb suffix) -- the retention gate's input
#   RUBYSPEC_GATE=1       skip the CRuby oracle (gate runs re-check examples
#                         already known oracle-clean; CRuby need not be present)
#   RUBYSPEC_JOBS=<n>     parallelism (default: nproc-2, min 1)
#   RUBYSPEC_OPT=-O0      override Spinel's default -O2 for these examples
#   GATE_CACHE=0          compile and run every example: by default an example
#                         whose generated C, source and build inputs are those
#                         of an earlier PASS reuses that PASS (the result
#                         cache, tools/result_cache.sh; the Makefile's comment
#                         above RUN_ONE_TEST has the reasoning)
set -u
DIR="${1:?usage: run.sh EXTRACTED_DIR [out.tsv]}"
OUT="${2:-$DIR/results.tsv}"
SPINEL="${SPINEL:-bin/spinel}"
ONLY="${RUBYSPEC_ONLY:-}"
GATE="${RUBYSPEC_GATE:-}"
case "${RUBYSPEC_OPT:-}" in
  ''|-O[0123gs]) ;;
  *) echo "rubyspec: invalid RUBYSPEC_OPT: $RUBYSPEC_OPT" >&2; exit 2 ;;
esac
JOBS="${RUBYSPEC_JOBS:-}"
if [ -z "$JOBS" ]; then
  JOBS=$(( $(nproc 2>/dev/null || echo 4) - 2 )); [ "$JOBS" -lt 1 ] && JOBS=1
fi
# The per-example limit: 10 s of the example's CPU time with a backstop on the
# clock (scripts/spinel-timeout.c), so a loaded machine does not turn a slow
# example into an ERROR. The helper is built beside the spinel being run; with
# none there (a standalone run), the system `timeout` limits the clock.
TO="$(cd "$(dirname "$SPINEL")/.." && pwd)/build/spinel-timeout"
[ -x "$TO" ] || TO=timeout
TDIR=$(mktemp -d "${TMPDIR:-/tmp}/rubyspec-run.XXXXXX")
trap 'rm -rf "$TDIR"' EXIT

# The result cache. An example's key is its generated C and source plus RC_FP:
# what the driver links against (the runtime archives and package objects
# beside the spinel it runs), the headers the C includes, the driver's own
# source (src/main.c assembles the cc line, src/csplit.c splits a large unit),
# the C compiler it calls (`cc`) and RC_HARNESS, bumped when this file's
# classification changes. Only a PASS is stored. The driver runs CACHE_HIT
# with the Ruby and generated C paths as arguments. Only exit 0 skips cc.
# A driver from before the hook uses a separate -c invocation for the lookup.
RC="$(cd "$(dirname "$0")/.." && pwd)/result_cache.sh"
CACHE_SCRIPT="${RC%/*}/rubyspec/cache_hit.sh"
CACHE_HIT=""
RC_HARNESS=1
RC_FP=
if [ "${GATE_CACHE:-1}" != 0 ]; then
  RC_ROOT=$(cd "$(dirname "$SPINEL")/.." && pwd)
  # The packages' objects a program links, not their _pic.o twins: those are
  # for shared objects (Makefile, runtime-pic), no example links one, and the
  # corpus leg builds them while this leg runs, so counting them gave the
  # next gate another fingerprint and every example ran again.
  RC_FP=$(cd "$RC_ROOT" && RC_CC=cc "$RC" fp lib/libspinel_rt.a lib/libspinel_rt_mt.a \
    $(ls packages/*/*.o 2>/dev/null | grep -v '_pic\.o$') \
    src/main.c src/csplit.c -- "rubyspec $RC_HARNESS $GATE${RUBYSPEC_OPT:+ $RUBYSPEC_OPT}")
  if [ -n "$RC_FP" ] && [[ $("$SPINEL" --help 2>&1) == *'SPINEL_SKIP_BUILD_IF='* ]]; then
    CACHE_HIT="$CACHE_SCRIPT"
  fi
fi

# A SPINEL override can name an older driver. Ask the same predicate about
# its -c output and fall through to the ordinary build on a miss.
build_one() {
  local f="$1" bin="$2"
  local -x RUBYSPEC_CACHE_SLOT="$bin"
  local -a compile=("$SPINEL" "$f")
  # Older drivers only accept the separated spelling.
  if [ -n "${RUBYSPEC_OPT:-}" ]; then compile+=(-O "${RUBYSPEC_OPT#-O}"); fi
  if [ -n "$RC_FP" ] && [ -z "$CACHE_HIT" ]; then
    local hit=0
    if "${compile[@]}" -c -o "$bin.c" >/dev/null 2>&1 && sh "$CACHE_SCRIPT" "$f" "$bin.c"; then hit=1; fi
    rm -f "$bin.c"
    [ "$hit" = 0 ] || return 0
  fi
  SPINEL_SKIP_BUILD_IF="$CACHE_HIT" "${compile[@]}" -o "$bin"
}

# classify_one FILE: write the example's TSV row to $TDIR/rows/<bn>.
# Runs in a parallel worker, so it writes its own file (no shared append).
classify_one() {
  local f="$1"
  local bn=${f##*/}
  bn=${bn%.rb}
  local row="$TDIR/rows/$bn"
  local bin="$TDIR/bin-$bn"
  if [ -z "$GATE" ]; then
    # CRuby oracle first: a skewed extraction must not count against spinel.
    # REF_RUBY names the reference Ruby (CRuby 4.0): under an older one an example 4.0 passes is
    # called skewed and drops out of the manifest. Unset, the first `ruby` on PATH.
    local cr; cr=$("$TO" 10 ${REF_RUBY:-ruby} "$f" 2>/dev/null | tail -1)
    if [[ $cr != *fail=0* ]]; then
      echo -e "$bn\tHARNESS-SKEW\t${cr:-crash}" > "$row"; return
    fi
  fi
  # The driver asks about its generated C before starting cc. A miss builds
  # from that same file; a frontend refusal reaches the classifier directly.
  local diag ckey=""
  if diag=$(build_one "$f" "$bin" 2>&1 >/dev/null) && [ -s "$bin.hit" ] && [ ! -x "$bin" ]; then
    printf '%s\t%s\n' "$bn" "$(<"$bin.hit")" > "$row"; return
  fi
  if [ ! -x "$bin" ]; then
    local reason; reason=$(grep -oE "unsupported [^:]*|syntax errors? found|Parse errors|cannot [a-z ]*|error: [^(]*" <<<"$diag" | head -1)
    # a refusal in the compiler's present wording ("Refinements are not
    # supported by AOT compilation: ...", "undefined method 'x' for a Class:
    # ...") matches none of the forms above; take its message up to the
    # explanation. Read as "unknown", 40% of the rejects hid their construct
    # from the ranking and from gen_manifest's by-design ledger.
    [ -z "$reason" ] && reason=$(sed -nE 's/^spinel: [^ ]+:[0-9]+: //p' <<<"$diag" |
      grep -v '^warning:' | head -1 | sed -E 's/: .*//; s/ \(see docs[^)]*\)//')
    # a rejected call names its method: append it so the reject ranking (and
    # the by-design ledger's rules) can see WHICH call, not just "a call"
    case "$reason" in unsupported*call*|unsupported*argument*)
      local mn; mn=$(grep -oE 'CallNode `[A-Za-z_0-9?!=<>]+`' <<<"$diag" | head -1 | sed 's/CallNode //')
      [ -n "$mn" ] && reason="$reason $mn";;
    esac
    printf '%s\tREJECT\t%s\n' "$bn" "${reason:-unknown}" > "$row"; return
  fi
  local rc last sample=""
  # run output goes to a file, NOT a shell variable: an example that prints
  # unboundedly (1.upto(Infinity)) would otherwise balloon the worker
  local run_out="$TDIR/out-$bn"
  "$TO" 10 "$bin" > "$run_out" 2>&1; rc=$?
  # Most examples print just the report. A NUL or 128 bytes makes read
  # succeed, so only use the sample when we reached EOF first.
  if ! LC_ALL=C IFS= read -r -d '' -n 128 sample < "$run_out" &&
      [[ $sample == 'MSPEC-DONE '*$'\n' && ${sample%$'\n'} != *$'\n'* ]]; then
    last=${sample%$'\n'}
  else
    last=$(tail -c 4096 "$run_out" | tail -1)
  fi
  rm -f "$bin" "$run_out"
  if [ $rc -ne 0 ] || [[ $last != *MSPEC-DONE* ]]; then
    # the last line is what the program died with (an uncaught exception's
    # message, if it raised one): gen_manifest's ledger reads it, as it reads
    # a reject's reason
    last=${last//$'\t'/ }; last=${last//$'\r'/}
    printf '%s\tERROR\trc=%s %s\n' "$bn" "$rc" "${last:0:200}" > "$row"
  elif [[ $last == *fail=0* ]]; then
    echo -e "$bn\tPASS\t$last" > "$row"
    if [ -f "$bin.key" ]; then IFS= read -r ckey < "$bin.key"; fi
    [ -n "$ckey" ] && echo -e "PASS\t$last" | "$RC" put "$ckey"
  else
    echo -e "$bn\tFAIL\t$last" > "$row"
  fi
}
export -f build_one classify_one
export TDIR SPINEL GATE RC RC_FP CACHE_SCRIPT CACHE_HIT TO

mkdir -p "$TDIR/rows"
if [ -n "$ONLY" ]; then
  # one path per listed basename; a listed example missing from the
  # extraction is an immediate error (manifest and extraction diverged)
  : > "$TDIR/files"
  missing=0
  while IFS= read -r bn; do
    [ -z "$bn" ] && continue
    if [ -f "$DIR/$bn.rb" ]; then echo "$DIR/$bn.rb" >> "$TDIR/files"
    else echo "rubyspec: listed example missing from extraction: $bn" >&2; missing=1; fi
  done < "$ONLY"
  [ "$missing" -ne 0 ] && exit 2
else
  ls "$DIR"/*.rb > "$TDIR/files"
fi

# Amortize Bash startup on large suites. Keep at least four batches per
# worker so a few slow examples need not hold up the rest of the queue.
batch=$(awk -v jobs="$JOBS" 'END {
  n = jobs > 0 ? int(NR / (4 * jobs)) : 1
  print (n < 1 ? 1 : n > 8 ? 8 : n)
}' "$TDIR/files") || exit 1
(
  set -o pipefail
  LC_ALL=C tr '\n' '\0' < "$TDIR/files" | xargs -0 -P "$JOBS" -n "$batch" bash -c '
    for f do
      classify_one "$f"
      bn=${f##*/}
      [ -s "$TDIR/rows/${bn%.rb}" ] || exit 1
    done
  ' _
) || exit 1

# The glob orders the rows by example name. Batch them within the argv limit.
rows=("$TDIR"/rows/*)
if [ -f "${rows[0]:-}" ]; then
  printf '%s\0' "${rows[@]}" | xargs -0 cat > "$OUT" || exit 1
else
  : > "$OUT" || exit 1
fi

pass=$(awk -F'\t'   '$2=="PASS"' "$OUT" | wc -l)
fail=$(awk -F'\t'   '$2=="FAIL"' "$OUT" | wc -l)
reject=$(awk -F'\t' '$2=="REJECT"' "$OUT" | wc -l)
error=$(awk -F'\t'  '$2=="ERROR"' "$OUT" | wc -l)
skew=$(awk -F'\t'   '$2=="HARNESS-SKEW"' "$OUT" | wc -l)
total=$((pass+fail+reject+error))
echo "rubyspec: $pass PASS / $fail FAIL / $reject REJECT / $error ERROR  (of $total; +$skew harness-skew excluded)"
echo "--- top reject reasons ---"
awk -F'\t' '$2=="REJECT"{print $3}' "$OUT" | sort | uniq -c | sort -rn | head -12
