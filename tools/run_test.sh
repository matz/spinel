#!/bin/sh
# `spinel run` / `spinel irb` interpreter dispatch test (`make run-test`).

set -u

SPINEL="${SPINEL:-bin/spinel}"
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
D=$(mktemp -d "${TMPBASE}/spinel-runtest.XXXXXX") || exit 1
trap 'rm -rf "$D"' EXIT
trap 'rm -rf "$D"; trap - EXIT; exit 130' INT
trap 'rm -rf "$D"; trap - EXIT; exit 143' TERM

ok=1
fail() { echo "run-test: FAIL ($1: rc=$rc)"; echo "$out"; ok=0; }

cp "$SPINEL" "$D/spinel"
for c in run irb; do
  out=$("$D/spinel" "$c" build a 2>&1); rc=$?
  [ "$rc" -eq 4 ] && printf '%s\n' "$out" | grep -q 'build it with `make fluxpinel`' || fail "$c with no interpreter"
done

printf '#!/bin/sh\necho "args: $*"\nexit 7\n' > "$D/fluxpinel"
chmod +x "$D/fluxpinel"
for c in run irb; do
  out=$("$D/spinel" "$c" build -e 'p 1' -- x 2>&1); rc=$?
  [ "$rc" -eq 7 ] && [ "$out" = "args: build -e p 1 -- x" ] || fail "$c with the arguments and the status"
done

if [ "$ok" -eq 1 ]; then echo "run-test: pass"; else exit 1; fi
