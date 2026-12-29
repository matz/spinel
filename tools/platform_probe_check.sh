#!/bin/sh
# RUBY_PLATFORM comes from the compiler's predefines (probe_target_platform in
# src/main.c), read through the shell SPINEL_SHELL names under MSYS2. With
# MSYS_NO_PATHCONV=1 that sh no longer turns /dev/null in an argument into a
# path a native compiler opens, so the probe read nothing, RUBY_PLATFORM was
# unknown, and a library guarded by the platform was refused. The setting
# changes nothing elsewhere: the program compiles alike with it and without.
SPINEL=${SPINEL:-bin/spinel}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-platprobe.XXXXXX") || exit 2
trap 'rm -rf "$tmp"' EXIT
ok=1
fail() { echo "platform-probe-test: FAIL ($1)"; ok=0; }

cat > "$tmp/main.rb" <<'RB'
if RUBY_PLATFORM == "spinel-no-such-platform"
  ffi_lib "spinel_no_such_library"
end
puts RUBY_PLATFORM
RB
cd "$tmp" || exit 2
"$OLDPWD/$SPINEL" main.rb -S > plain.c 2> plain.err
plain=$?
MSYS_NO_PATHCONV=1 "$OLDPWD/$SPINEL" main.rb -S > noconv.c 2> noconv.err
noconv=$?
[ "$plain" = "$noconv" ] || { cat noconv.err; fail "exit $noconv with MSYS_NO_PATHCONV=1, $plain without"; }
cmp -s plain.c noconv.c || fail "MSYS_NO_PATHCONV=1 changed the generated C"

[ "$ok" = 1 ] && echo "platform-probe-test: OK"
[ "$ok" = 1 ]
