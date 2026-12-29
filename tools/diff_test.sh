#!/bin/sh
# End-to-end `spinel diff` plumbing test suite (`make diff-test`).

set -u

SPINEL_BIN="${SPINEL_BIN:-${SPINEL:-bin/spinel}}"
case "$SPINEL_BIN" in
  /*|[A-Za-z]:/*) SPINEL_ABS="$SPINEL_BIN" ;;
  *)              SPINEL_ABS="$(pwd)/$SPINEL_BIN" ;;
esac

if ! command -v ruby >/dev/null 2>&1; then
  echo "diff-test: skipped (needs ruby)"
  exit 0
fi

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
TMPDIR=$(mktemp -d "${TMPBASE}/spinel-difftest.XXXXXX") || exit 1
export TMPDIR
trap 'rm -rf "$TMPDIR"' EXIT
trap 'rm -rf "$TMPDIR"; trap - EXIT; exit 130' INT
trap 'rm -rf "$TMPDIR"; trap - EXIT; exit 143' TERM

ok=1
mkdir -p "$TMPDIR/work dir/bin" && ln -s "work dir/bin" "$TMPDIR/link" || exit 1
src="$TMPDIR/work dir/it's here.rb"
printf 'puts ENV["SPINEL_DIFF_REF"] || RUBY_ENGINE\n' > "$src" || exit 1
printf '#!/bin/sh\nexport SPINEL_DIFF_REF=custom-ruby\nexec ruby "$@"\n' > "$TMPDIR/work dir/ref ruby" || exit 1
chmod +x "$TMPDIR/work dir/ref ruby" || exit 1

out=$(cd "$TMPDIR" && TMPDIR="$TMPDIR/work dir" "$SPINEL_ABS" diff "$src" --ruby "link/../ref ruby"); rc=$?
[ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q '^-custom-ruby$' && printf '%s\n' "$out" | grep -q '^+spinel$' || {
  echo "diff-test: FAIL (paths with spaces and an apostrophe: rc=$rc)"
  echo "$out"
  ok=0
}

out=$("$SPINEL_BIN" diff test/fixtures/diff/same.rb); rc=$?
[ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q '^spinel diff: same$' || { echo "diff-test: FAIL (same.rb: rc=$rc)"; echo "$out"; ok=0; }

out=$("$SPINEL_BIN" diff test/fixtures/diff/frozen_literal.rb); rc=$?
[ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q '^spinel diff: exception-diff$' && printf '%s\n' "$out" | grep -q 'FrozenError' || { echo "diff-test: FAIL (frozen_literal.rb: rc=$rc)"; echo "$out"; ok=0; }

out=$("$SPINEL_BIN" diff test/fixtures/diff/refused.rb); rc=$?
[ "$rc" -eq 2 ] && printf '%s\n' "$out" | grep -q '^spinel diff: compile-error$' || { echo "diff-test: FAIL (refused.rb: rc=$rc)"; echo "$out"; ok=0; }

out=$("$SPINEL_BIN" diff test/fixtures/diff/confirmation.rb -- crash); rc=$?
[ "$rc" -eq 3 ] && printf '%s\n' "$out" | grep -q '^spinel diff: crash$' && printf '%s\n' "$out" | grep -q 'second run).*SIGKILL' || { echo "diff-test: FAIL (confirmation crash: rc=$rc)"; echo "$out"; ok=0; }

out=$("$SPINEL_BIN" diff test/fixtures/diff/confirmation.rb --timeout 15 -- timeout); rc=$?
[ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q '^spinel diff: timeout$' && printf '%s\n' "$out" | grep -q 'second run).*timed out' || { echo "diff-test: FAIL (confirmation timeout: rc=$rc)"; echo "$out"; ok=0; }

"$SPINEL_BIN" diff --emit-issue "$TMPDIR/spinel-diff-test.md" test/fixtures/diff/frozen_literal.rb >/dev/null
grep -q '^spinel diff: exception-diff$' "$TMPDIR/spinel-diff-test.md" || { echo "diff-test: FAIL (--emit-issue wrote no report)"; ok=0; }
rm -f "$TMPDIR/spinel-diff-test.md"

ls "$TMPDIR"/spinel-diff-* >/dev/null 2>&1 && { echo "diff-test: FAIL (scratch files left behind)"; ok=0; }

out=$("$SPINEL_BIN" diff test/fixtures/diff/same.rb --keep-tmp) || ok=0
kept=$(printf '%s\n' "$out" | sed -n 's/^  scratch kept under //p')
"$SPINEL_BIN" diff test/fixtures/diff/same.rb >/dev/null && [ -n "$kept" ] && [ -s "$kept/same.rb.ref.out" ] || {
  echo "diff-test: FAIL (second run lost the kept output)"
  ok=0
}

"$SPINEL_BIN" diff /nonexistent.rb >/dev/null 2>&1
[ $? -eq 4 ] || { echo "diff-test: FAIL (a missing file is the tool's own error, exit 4)"; ok=0; }

if [ "$ok" -eq 1 ]; then echo "diff-test: pass"; else exit 1; fi
