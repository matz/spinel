#!/bin/sh
# --poll-hook (sp_sched.h): test/poll_hook/hook.rb built with the option
# reaches its hook from a pure loop and a loop that allocates, not from a
# recursion with no loop; built without it, it never does (the hook is set, no poll calls it).
set -e
: "${SPINEL:=./bin/spinel}"
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
"$SPINEL" test/poll_hook/hook.rb --poll-hook -o "$d/on" >/dev/null
SPINEL_POLL_EVERY=1000 "$d/on" > "$d/on.out"
if ! cmp -s "$d/on.out" test/poll_hook/hook.rb.expected; then
  echo "poll-hook-test: FAIL (--poll-hook)"; diff "$d/on.out" test/poll_hook/hook.rb.expected; exit 1
fi
"$SPINEL" test/poll_hook/hook.rb -o "$d/off" >/dev/null
SPINEL_POLL_EVERY=1000 "$d/off" > "$d/off.out"
if grep -q some "$d/off.out"; then
  echo "poll-hook-test: FAIL (a build without --poll-hook polled)"; cat "$d/off.out"; exit 1
fi
echo "poll-hook-test: pass"
