#!/bin/sh
# End-to-end `spinel bisect` plumbing test suite (`make bisect-test`).

set -u

SPINEL_BIN="${SPINEL_BIN:-${SPINEL:-bin/spinel}}"
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
TMPDIR=$(mktemp -d "${TMPBASE}/spinel-bisect-test.XXXXXX") || exit 1
export TMPDIR
trap 'rm -rf "$TMPDIR"' EXIT
trap 'rm -rf "$TMPDIR"; trap - EXIT; exit 130' INT
trap 'rm -rf "$TMPDIR"; trap - EXIT; exit 143' TERM

ok=1
B=test/fixtures/bisect
f=test/gc_root_elided_array_slot.rb
fail() { echo "bisect-test: FAIL ($1: rc=$rc)"; echo "$out"; ok=0; }

out=$(CULPRITS='root-elide@Lut#load:@lut' "$SPINEL_BIN" bisect "$f" --oracle-cmd "$B/oracle.sh" 2>&1); rc=$?
[ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q '^spinel bisect: localized$' &&
  [ "$(printf '%s\n' "$out" | grep '^key ')" = 'key root-elide@Lut#load:@lut' ] || fail "one decision"

out=$(CULPRITS='root-frame@Sprites#place gc-save@Lut#load' "$SPINEL_BIN" bisect "$f" --oracle-cmd "$B/oracle.sh" 2>&1); rc=$?
[ "$rc" -eq 0 ] && [ "$(printf '%s\n' "$out" | grep '^key ' | sort | tr '\n' ' ')" = 'key gc-save@Lut#load key root-frame@Sprites#place ' ] ||
  fail "two decisions that are only wrong together"

out=$("$SPINEL_BIN" bisect "$f" --oracle-cmd "$B/oracle.sh" 2>&1); rc=$?
[ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q '^spinel bisect: no keyed decision changes the answer$' || fail "wrong with every decision denied"

out=$(CULPRITS='root-elide@Lut#load:@lut' BREAKS='root-elide@Lut#load:@lut' WITH='gc-save@Lut#load' \
  "$SPINEL_BIN" bisect "$f" --oracle-cmd "$B/oracle.sh" 2>&1); rc=$?
[ "$rc" -eq 0 ] && [ "$(printf '%s\n' "$out" | grep '^key ' | sort | tr '\n' ' ')" = 'key gc-save@Lut#load key root-elide@Lut#load:@lut ' ] &&
  printf '%s\n' "$out" | grep -q 'not judged$' || fail "a culprit that cannot be judged without another key"

out=$(CULPRITS='root-elide@Lut#load:@lut' BREAKS='gc-save@Lut#load' WITH='root-elide@Lut#load:@lut' \
  "$SPINEL_BIN" bisect "$f" --oracle-cmd "$B/oracle.sh" 2>&1); rc=$?
[ "$rc" -eq 0 ] && [ "$(printf '%s\n' "$out" | grep '^key ')" = 'key root-elide@Lut#load:@lut' ] &&
  printf '%s\n' "$out" | grep -q 'denied the program could not be judged' || fail "the rest does not build without the culprit"

out=$("$SPINEL_BIN" bisect "$f" --oracle-cmd 'sleep 20 | cat' --timeout 1 2>&1); rc=$?
[ "$rc" -eq 3 ] && printf '%s\n' "$out" | grep -q 'could not be judged' || fail "an oracle past the time limit tells nothing"

out=$("$SPINEL_BIN" bisect "$f" --expected "$f.expected" 2>&1); rc=$?
[ "$rc" -eq 2 ] && printf '%s\n' "$out" | grep -q '^spinel bisect: nothing to bisect$' || fail "a program that is right"

out=$("$SPINEL_BIN" bisect "$f" 2>&1); rc=$?
[ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'does the same with every keyed decision denied' || fail "no oracle, a program no decision changes"

out=$("$SPINEL_BIN" bisect "$f" --oracle-cmd "{} | cmp -s - $f.expected" 2>&1); rc=$?
[ "$rc" -eq 2 ] || fail "an oracle command handed the binary"

out=$(SPINEL="$B/fake_spinel.sh" "$SPINEL_BIN" bisect "$B/fake.rb" 2>&1); rc=$?
[ "$rc" -eq 0 ] && [ "$(printf '%s\n' "$out" | grep '^key ')" = 'key nn-read@fake.rb:2:5:x' ] &&
  printf '%s\n' "$out" | grep -q 'does what the reference does' || fail "no oracle, one decision changes the output"

out=$(SPINEL="$B/fake_spinel.sh" "$SPINEL_BIN" bisect "$B/fake.rb" --expected "$B/fake.expected" 2>&1); rc=$?
[ "$rc" -eq 0 ] && [ "$(printf '%s\n' "$out" | grep '^key ')" = 'key nn-read@fake.rb:2:5:x' ] &&
  printf '%s\n' "$out" | grep -q 'wrong with every keyed decision denied as well' &&
  printf '%s\n' "$out" | grep -q 'answers as it does with every keyed decision denied' && ! printf '%s\n' "$out" | grep -q 'is right' ||
  fail "wrong either way, differently"

out=$(FAKE_BREAK=1 SPINEL="$B/fake_spinel.sh" "$SPINEL_BIN" bisect "$B/fake.rb" 2>&1); rc=$?
[ "$rc" -eq 3 ] && printf '%s\n' "$out" | grep -q '^spinel bisect: inconclusive$' && ! printf '%s\n' "$out" | grep -q '^key ' ||
  fail "the deciding subset does not build"

out=$(FAKE_UNSTEADY=1 SPINEL="$B/fake_spinel.sh" "$SPINEL_BIN" bisect "$B/fake.rb" 2>&1); rc=$?
[ "$rc" -eq 3 ] && printf '%s\n' "$out" | grep -q 'does not do the same twice' && ! printf '%s\n' "$out" | grep -q '^key ' ||
  fail "a program that differs from run to run"

if command -v ruby >/dev/null 2>&1 && [ -x bin/spinel-diff ]; then
  out=$("$SPINEL_BIN" bisect test/fixtures/diff/same.rb --cruby 2>&1); rc=$?
  [ "$rc" -eq 2 ] || fail "--cruby on a program both runtimes agree on"
fi

out=$("$SPINEL_BIN" bisect /nonexistent.rb 2>&1); rc=$?; [ "$rc" -eq 4 ] || fail "a missing file is the tool's own error, exit 4"
out=$("$SPINEL_BIN" bisect "$f" --no-such-option 2>&1); rc=$?; [ "$rc" -eq 4 ] || fail "an unknown option, exit 4"
out=$(SPINEL=/nonexistent/spinel SPINEL_DIR= PATH=/nonexistent "$SPINEL_BIN" bisect "$f" 2>&1); rc=$?
[ "$rc" -eq 4 ] || fail "no compiler, exit 4"

out=$(ls -A "$TMPDIR")
[ -z "$out" ] || { rc=0; fail "scratch files left behind"; }

if [ "$ok" -eq 1 ]; then echo "bisect-test: pass"; else exit 1; fi
