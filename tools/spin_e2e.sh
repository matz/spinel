#!/bin/sh
# spin end-to-end check: scaffold -> path dep -> git dep -> lock -> vendor ->
# offline -> test, all hermetic (file:// git remote, scratch HOME cache).
# Usage: tools/spin_e2e.sh <spin-binary>   (run from the repo root)
set -e
# The fixture repositories are scratch: the user's own git settings (a signing key whose
# agent may be locked) must not reach their commits and tags, nor spin's own git calls.
export GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=commit.gpgsign GIT_CONFIG_VALUE_0=false \
       GIT_CONFIG_KEY_1=tag.gpgsign GIT_CONFIG_VALUE_1=false

SPIN=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
WORK=$(mktemp -d "${TMPDIR:-/tmp}/spin-e2e.XXXXXX")
WORK=$(cd "$WORK" && pwd -P)   # spin answers resolved paths, and macOS's TMPDIR is under /var, a link
export XDG_CACHE_HOME="$WORK/cache"
trap 'rm -rf "$WORK"' EXIT

fail() { echo "spin-e2e FAIL: $1" >&2; exit 1; }
expect() { # expect <label> <want> <got>
  [ "$3" = "$2" ] || fail "$1: want [$2] got [$3]"
}

cd "$WORK"

# --- scaffold + run -----------------------------------------------------------
"$SPIN" new app >/dev/null
cd app

# --- `<command> --help` answers with the usage and runs nothing (#4507) ---------
"$SPIN" pack --help 2>&1 | grep -q '^  pack \[name\]' || fail "pack --help: usage does not list pack"
[ ! -d build/pack ] || fail "pack --help: ran the pack"
"$SPIN" build -h 2>&1 | grep -q '^usage: spin' || fail "build -h: no usage"
[ ! -f build/bin/app ] || fail "build -h: built"

expect "scaffold run" "Hello from app" "$("$SPIN" run 2>&1 | tail -1)"

# --- the allocator is found where pkg-config says it is -------------------------
# `[package] allocator` links as a bare -l<name>, which the linker looks for
# only in its default directories; Homebrew's jemalloc on Apple Silicon lives
# in /opt/homebrew/lib, outside them, and failed to link although installed.
# spin puts pkg-config's -L directories into its flags as --link -L<dir>. A
# stand-in library in a directory no linker searches, and a stand-in
# pkg-config that knows it, make the case portable. The directory has a space
# in its name, which pkg-config writes escaped ("lib\ dir"), and the build
# inherits a LIBRARY_PATH with an apostrophe in it; neither may break the
# lookup or the command it ends up in.
mkdir -p "$WORK/alloc/lib dir" "$WORK/alloc/bin"
printf 'int spin_e2e_fake_allocator;\n' > "$WORK/alloc/fake.c"
${CC:-cc} -c "$WORK/alloc/fake.c" -o "$WORK/alloc/fake.o"
ar rcs "$WORK/alloc/lib dir/libspine2efakealloc.a" "$WORK/alloc/fake.o"
cat > "$WORK/alloc/bin/pkg-config" <<EOF
#!/bin/sh
[ "\$1 \$2" = "--libs-only-L spine2efakealloc" ] && { echo "-L$WORK/alloc/lib\\\\ dir"; exit 0; }
exit 1
EOF
chmod +x "$WORK/alloc/bin/pkg-config"
"$WORK/alloc/bin/pkg-config" --libs-only-L spine2efakealloc | grep -q 'lib\\ dir$' ||
  fail "allocator: stand-in pkg-config does not escape the space"
cp spin.toml spin.toml.orig
printf '\n[package]\nallocator = "spine2efakealloc"\n' >> spin.toml
"$SPIN" clean >/dev/null
if env -u LIBRARY_PATH "$SPIN" build >/dev/null 2>&1; then
  fail "allocator: linked a library nothing says where to find"
fi
PATH="$WORK/alloc/bin:$PATH" LIBRARY_PATH="$WORK/alloc/it's elsewhere" "$SPIN" build >/dev/null 2>&1 ||
  fail "allocator: not found in the directory pkg-config reports"
expect "allocator run" "Hello from app" "$(./build/bin/app 2>&1 | tail -1)"
# `spin flags` carries the directory beside the library, so a driver that
# compiles with the printed flags links what `spin build` links.
PATH="$WORK/alloc/bin:$PATH" "$SPIN" flags > "$WORK/alloc/flags.out" 2>/dev/null
grep -q -- "--link -lspine2efakealloc --link '-L$WORK/alloc/lib dir'" "$WORK/alloc/flags.out" ||
  fail "allocator: spin flags does not carry the library's directory: $(cat "$WORK/alloc/flags.out")"
SPINEL_BIN=$(dirname "$SPIN")/spinel
eval "env -u LIBRARY_PATH \"\$SPINEL_BIN\" bin/app.rb $(cat "$WORK/alloc/flags.out") -o \"\$WORK/alloc/driver\"" >/dev/null 2>&1 ||
  fail "allocator: a driver compiling with spin flags did not link"
expect "allocator driver run" "Hello from app" "$("$WORK/alloc/driver" 2>&1 | tail -1)"
# A directory of plain path characters is printed bare: $(spin flags) splits it.
ln -s "$WORK/alloc/lib dir" "$WORK/alloc/plainlib"
cat > "$WORK/alloc/bin/pkg-config" <<EOF
#!/bin/sh
[ "\$1 \$2" = "--libs-only-L spine2efakealloc" ] && { echo "-L$WORK/alloc/plainlib"; exit 0; }
exit 1
EOF
env -u LIBRARY_PATH "$SPINEL_BIN" bin/app.rb $(PATH="$WORK/alloc/bin:$PATH" "$SPIN" flags 2>/dev/null) -o "$WORK/alloc/driver2" >/dev/null 2>&1 ||
  fail "allocator: the words of spin flags did not link with a plain directory"
# The directory is the build host's: a pack does not carry it.
PATH="$WORK/alloc/bin:$PATH" "$SPIN" pack >/dev/null 2>&1 || fail "allocator: pack failed"
if grep -rq "alloc/plainlib" build/pack; then fail "allocator: the pack holds the host's library directory"; fi
# Not a library name: refused before anything reaches a shell.
mv spin.toml.orig spin.toml
cp spin.toml spin.toml.orig
printf '\n[package]\nallocator = "x; touch %s/alloc/ran #"\n' "$WORK" >> spin.toml
if PATH="$WORK/alloc/bin:$PATH" "$SPIN" build >"$WORK/alloc/bad.out" 2>&1; then
  fail "allocator: built with an allocator that is not a library name"
fi
grep -q 'is not a library name' "$WORK/alloc/bad.out" || fail "allocator: no message for a non-name allocator"
[ ! -e "$WORK/alloc/ran" ] || fail "allocator: a non-name allocator reached a shell"
mv spin.toml.orig spin.toml
"$SPIN" clean >/dev/null

# --- `--` with no target ahead of it names every target, not `--` itself --------
# `spin build -- --profile` passes a compiler flag and names no target. The
# flag has to reach the compiler and every bin has to build; naming `--` as the
# target is the bug (it looked for bin/--.rb and built nothing).
"$SPIN" build -- --profile >/dev/null 2>&1 || fail "build -- <flag>: exited non-zero"
[ -f build/bin/app ] || fail "build -- <flag>: built no target"
[ -f build/bin/app.symbols.json ] || fail "build -- <flag>: flag never reached the compiler"
"$SPIN" clean >/dev/null
"$SPIN" build app -- --profile >/dev/null 2>&1 || fail "build <target> -- <flag>: exited non-zero"
[ -f build/bin/app.symbols.json ] || fail "build <target> -- <flag>: flag never reached the compiler"
"$SPIN" clean >/dev/null

# --- an emit-only flag after `--` is refused, and leaves the binary alone -----
# `spin build -- -c` used to write C SOURCE over build/bin/<target>, keep its
# executable bit and exit 0, so nothing said the binary was gone.
"$SPIN" build >/dev/null 2>&1 || fail "build before emit-only check: exited non-zero"
before=$(od -An -c -N 4 build/bin/app | tr -d ' \n')
"$SPIN" build -- -c >/dev/null 2>&1 && fail "build -- -c: exited zero"
[ -f build/bin/app ] || fail "build -- -c: removed the binary"
after=$(od -An -c -N 4 build/bin/app | tr -d ' \n')
expect "build -- -c leaves the binary" "$before" "$after"
"$SPIN" clean >/dev/null

# --- `spin test -- <flags>` passes compiler flags --------------------------------
# `spin test` passed the compiler -O 1 and the project's flags, and dropped the
# words after `--`. A run with flags builds into build/test-flags/ and compiles
# each time: with the inputs backdated, a reused binary would pass the
# default-mode run after the promote run, or print "(cached)".
printf 'x = 4611686018427387904 + ARGV.size\nputs x * 4\n' > test/ovf_test.rb
printf '18446744073709551616\n' > test/ovf_test.rb.expected
find . -path ./build -prune -o -type f -exec touch -t 200001010000 {} +
expect "test (default mode raises)" "0/1 passed" "$("$SPIN" test ovf_test.rb 2>&1 | tail -1)"
expect "test -- <flag>" "1/1 passed" "$("$SPIN" test ovf_test.rb -- --int-overflow=promote 2>&1 | tail -1)"
[ -x build/test-flags/ovf_test ] || fail "test -- <flag>: no binary in build/test-flags/"
expect "test -- <flag> (compiled again)" "ok   ovf_test.rb" "$("$SPIN" test ovf_test.rb -- --int-overflow=promote 2>&1 | grep '^ok')"
expect "test (default mode after -- <flag>)" "0/1 passed" "$("$SPIN" test ovf_test.rb 2>&1 | tail -1)"
"$SPIN" test ovf_test.rb -- -c >/dev/null 2>&1 && fail "test -- -c: exited zero"
rm -f test/ovf_test.rb test/ovf_test.rb.expected
# A word after `--` is one word to the compiler: a directory whose name has
# spaces and ` -c ` in it, through the shell (build) and through xargs (test).
mkdir -p "$WORK/inc -c dir"
printf 'def helper = "h"\n' > "$WORK/inc -c dir/helper.rb"
printf 'require "helper"\nputs helper\n' > test/inc_test.rb
printf 'h\n' > test/inc_test.rb.expected
expect "test -- -I <dir with a space>" "1/1 passed" "$("$SPIN" test inc_test.rb -- -I "$WORK/inc -c dir" 2>&1 | tail -1)"
cp test/inc_test.rb bin/inc.rb
"$SPIN" build inc -- -I "$WORK/inc -c dir" >/dev/null 2>&1 || fail "build -- -I <dir with a space>: exited non-zero"
expect "build -- -I <dir with a space>" "h" "$(build/bin/inc)"
"$SPIN" clean >/dev/null
rm -rf bin/inc.rb test/inc_test.rb test/inc_test.rb.expected "$WORK/inc -c dir"

# --- a manifest key outside the keys spin reads gets a warning on stderr ----------
# `[build] spinel-flags` left the build as it was, and stderr was empty.
cp spin.toml spin.toml.orig
printf '[package]\nname = "app"\nversion = "0.1.0"\n' >> spin.toml
[ -z "$("$SPIN" flags 2>&1 >/dev/null)" ] || fail "manifest of keys spin reads: warned"
printf '\n[build]\nspinel-flags = ["--int-overflow=wrap"]\n' >> spin.toml
"$SPIN" flags 2>&1 >/dev/null | grep -q '^spin: spin.toml: \[build\] spinel-flags is ignored' || fail "unread manifest key: no warning"
cp spin.toml.orig spin.toml
printf '\n[package]\nname = "app"\nversion = "0.1.0"\n\n[build.0]\nworkdir = "native"\ncommand = "make"\n' >> spin.toml
"$SPIN" flags 2>&1 >/dev/null | grep -q '^spin: spin.toml: \[build\.0\] workdir is ignored' || fail "plain [build.0] table: no workdir warning"
"$SPIN" flags 2>&1 >/dev/null | grep -q '^spin: spin.toml: \[build\.0\] command is ignored' || fail "plain [build.0] table: no command warning"
printf '\n[[build]]\nworkdir = "native"\ncommand = "make"\nbogus = "x"\n' >> spin.toml
"$SPIN" flags 2>&1 >/dev/null | grep -q '^spin: spin.toml: \[build\.0\] workdir is ignored' || fail "plain [build.0] beside [[build]]: lost warning"
"$SPIN" flags 2>&1 >/dev/null | grep -q '^spin: spin.toml: \[\[build\]\] bogus is ignored' || fail "unknown [[build]] key: no warning"
! "$SPIN" flags 2>&1 >/dev/null | grep -q '^spin: spin.toml: \[\[build\]\] workdir is ignored' || fail "valid [[build]] key: warned"
mv spin.toml.orig spin.toml

# --- library package (path dependency) --------------------------------------------
cd "$WORK"
"$SPIN" new spinel-ansi >/dev/null
rm -rf spinel-ansi/bin
printf '[package]\nname = "ansi"\n' > spinel-ansi/spin.toml
cat > spinel-ansi/ansi.rb <<'EOF'
module Ansi
  def self.red(s) = "\e[31m" + s + "\e[0m"
end
EOF

# --- git-source package (file:// remote) -------------------------------------------
mkdir gitgem
cd gitgem
git init -q
printf '[package]\nname = "greet"\n' > spin.toml
printf 'module Greet\n  def self.hi(n) = "hi " + n\nend\n' > greet.rb
git add spin.toml greet.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm init
cd "$WORK/app"

printf '[package]\nname = "app"\n\n[dependencies]\nansi = { path = "../spinel-ansi" }\ngreet = { git = "file://%s/gitgem" }\n' "$WORK" > spin.toml
printf 'require "ansi"\nrequire "greet"\nputs Ansi.red(Greet.hi("spin"))\n' > bin/app.rb

expect "fetch" "fetched 2 package(s)" "$("$SPIN" fetch 2>&1 | tail -1)"
WANT_OUT=$(printf '\033[31mhi spin\033[0m')
expect "run with deps" "$WANT_OUT" "$("$SPIN" run 2>&1 | tail -1)"

# --- lock ----------------------------------------------------------------------
"$SPIN" lock >/dev/null
[ -f spin.lock ] || fail "spin.lock not written"
grep -q '^\[lock\.greet\]$' spin.lock || fail "spin.lock lacks [lock.greet]"
grep -q '^ref = "[0-9a-f]\{40\}"$' spin.lock || fail "spin.lock lacks a full-SHA ref"

# --- add / remove edit the manifest --------------------------------------------
"$SPIN" add extra --path ../spinel-ansi >/dev/null
grep -q '^extra = ' spin.toml || fail "spin add didn't edit spin.toml"
"$SPIN" remove extra >/dev/null
grep -q '^extra = ' spin.toml && fail "spin remove didn't edit spin.toml"

# --- test: snapshot regen + CRuby parity fallback (both need dep -I) ------------
printf 'require "ansi"\nputs Ansi.red("t")\n' > test/color_test.rb
expect "test (CRuby parity)" "1/1 passed" "$("$SPIN" test 2>&1 | tail -1)"
"$SPIN" test --regen >/dev/null 2>&1
[ -s test/color_test.rb.expected ] || fail "test --regen wrote no snapshot"
expect "test (snapshot)" "1/1 passed" "$("$SPIN" test 2>&1 | tail -1)"

# a snapshot has to round-trip: `test --regen` then `test` must agree. regen
# took stdout alone while the comparison takes stdout+stderr, so any program
# writing to stderr regenerated a snapshot the next run could not match (#3405).
printf '$stderr.puts "err"\nputs "out"\n' > test/streams_test.rb
"$SPIN" test --regen streams_test.rb >/dev/null 2>&1
grep -q '^err$' test/streams_test.rb.expected || fail "test --regen dropped stderr"
expect "test (regen round-trip)" "1/1 passed" "$("$SPIN" test streams_test.rb 2>&1 | tail -1)"
rm -f test/streams_test.rb test/streams_test.rb.expected

# the compiler beside spin has to be an executable FILE. A checkout of the
# compiler repo cloned next to the project is a DIRECTORY of that name, and
# spin used to try to run it (#3407).
mkdir -p "$WORK/sib/spinel"
cp "$SPIN" "$WORK/sib/spin"
printf 'puts "sib"\n' > test/sib_test.rb        # fresh: must actually compile
# What it falls through TO is the compiler on PATH, so put it there rather than
# relying on the caller's: a developer shell usually has bin/ on PATH and CI
# does not, which is the difference between this passing everywhere and only
# passing locally.
expect "test (sibling spinel dir)" "1/1 passed" "$(PATH="$(dirname "$SPIN"):$PATH" "$WORK/sib/spin" test sib_test.rb 2>&1 | tail -1)"
rm -rf "$WORK/sib"; rm -f test/sib_test.rb test/sib_test.rb.expected

# a test binary older than the compiler is stale, also when spin is run by its
# bare name through PATH. $0 is then "spin" with no directory, the compiler
# beside spin was never found, and the compiler's mtime never entered the
# freshness bound: after a compiler upgrade every test came back "(cached)",
# still the old compiler's binary. Backdating the project and the binary
# stands in for the upgrade without touching the real compiler. A project of
# its own, with no dependencies: a dependency newer than the binary would force
# the recompile by itself and hide the bug.
cd "$WORK"
"$SPIN" new stale >/dev/null
cd stale
printf 'puts "stale"\n' > test/stale_test.rb
"$SPIN" test --regen stale_test.rb >/dev/null 2>&1
"$SPIN" test stale_test.rb >/dev/null 2>&1 || fail "test (stale compiler): first run failed"
find . -path ./build -prune -o -type f -exec touch -t 200001010000 {} +
touch -t 200001010001 build/test/stale_test
OUT=$(PATH="$(dirname "$SPIN"):$PATH" spin test stale_test.rb 2>&1) || true
case "$OUT" in
  *"(cached)"*) fail "test via PATH reused a binary older than the compiler: [$OUT]" ;;
esac
expect "test via PATH (stale binary)" "1/1 passed" "$(echo "$OUT" | tail -1)"
# An empty PATH component is the current directory, to the shell and so to
# spin's which. With PATH=":<decoy>" the shell runs ./spin, whose compiler sits
# beside it. which used to skip the empty component and answer the decoy spin
# further along, and spin then built with the decoy's compiler. The decoy
# compiler here only fails, so taking it fails the test.
mkdir -p "$WORK/decoy"
cp "$SPIN" "$WORK/decoy/spin"
printf '#!/bin/sh\necho "decoy compiler ran" >&2\nexit 1\n' > "$WORK/decoy/spinel"
chmod +x "$WORK/decoy/spinel"
ln -s "$SPIN" spin
ln -s "$(dirname "$SPIN")/spinel" spinel
printf 'puts "here"\n' > test/here_test.rb      # fresh: must actually compile
printf 'here\n' > test/here_test.rb.expected
OUT=$(PATH=":$WORK/decoy:$PATH" spin test here_test.rb 2>&1) || true
case "$OUT" in
  *"decoy compiler ran"*) fail "an empty PATH component: spin took the compiler of a later spin: [$OUT]" ;;
esac
expect "test via an empty PATH component" "1/1 passed" "$(echo "$OUT" | tail -1)"
cd "$WORK/app"; rm -rf "$WORK/stale" "$WORK/decoy"

# A runtime archive can change while bin/spinel and every Ruby input stay
# untouched. Use a private toolchain copy: changing a shared install's mtimes
# would race with the other gate legs. Only the selected archive is newer
# than each backdated application/test binary.
for layout in checkout installed; do
cd "$WORK"
"$SPIN" new runtime_stale >/dev/null
cd runtime_stale
printf 'puts "runtime test"\n' > test/runtime_test.rb
DEPS=$("$SPIN" flags --deps)
COMPILER=${DEPS%% *}
TOOLCHAIN=$(dirname "$COMPILER")
[ -f "$TOOLCHAIN/lib/libspinel_rt.a" ] || TOOLCHAIN=$(dirname "$TOOLCHAIN")
PRIVATE_BIN="$WORK/runtime-toolchain"
[ "$layout" = installed ] || PRIVATE_BIN="$PRIVATE_BIN/bin"
mkdir -p "$PRIVATE_BIN"
cp "$SPIN" "$PRIVATE_BIN/spin"
cp "$COMPILER" "$PRIVATE_BIN/spinel"
cp -R "$TOOLCHAIN/lib" "$WORK/runtime-toolchain/lib"
cp -R "$TOOLCHAIN/builtins" "$WORK/runtime-toolchain/builtins"
ISOLATED="$PRIVATE_BIN/spin"
find "$WORK/runtime-toolchain" -type f -exec touch -t 200001010000 {} +
"$ISOLATED" build >/dev/null 2>&1 || fail "runtime freshness: initial build"
"$ISOLATED" test --regen >/dev/null 2>&1 || fail "runtime freshness: initial test"
find . -path ./build -prune -o -type f -exec touch -t 200001010000 {} +
for archive in libspinel_rt.a libspinel_rt_mt.a; do
  touch -t 200001010000 "$WORK/runtime-toolchain/lib/"libspinel_rt*.a
  touch -t 200001010001 build/bin/runtime_stale
  touch -t 200001010002 "$WORK/runtime-toolchain/lib/$archive"
  OUT=$("$ISOLATED" build 2>&1) || fail "runtime freshness: build after $archive"
  case "$OUT" in *"(up to date)"*) fail "build reused a binary older than $archive" ;; esac
  expect "runtime freshness: rebuilt answer" "Hello from runtime_stale" "$(build/bin/runtime_stale)"
  find build/test -type f ! -name '*.expected' -exec touch -t 200001010001 {} +
  OUT=$("$ISOLATED" test 2>&1) || fail "runtime freshness: test after $archive"
  case "$OUT" in *"(cached)"*) fail "test reused a binary older than $archive" ;; esac
done
cd "$WORK/app"
rm -rf "$WORK/runtime_stale" "$WORK/runtime-toolchain"
done

# a build that FAILS must not be reported ok by the run phase: a failed compile
# leaves the previous binary where it was, and File.exist? read that as "it
# built", so `spin test` printed the parse error and then ran the executable an
# older source had produced (#4085).
printf 'puts "first"\n' > test/stale_test.rb
printf 'first\n' > test/stale_test.rb.expected
expect "test (builds once)" "1/1 passed" "$("$SPIN" test stale_test.rb 2>&1 | tail -1)"
printf 'def broken\n  puts "first"\n' > test/stale_test.rb   # no closing end
out=$("$SPIN" test stale_test.rb 2>&1) && status=0 || status=$?
expect "test (broken build is not ok)" "0/1 passed" "$(printf '%s\n' "$out" | tail -1)"
case "$out" in *"ok   stale_test.rb"*) fail "broken build still reported ok" ;; esac
if [ "$status" = "0" ]; then fail "broken build exited 0"; fi
rm -f test/stale_test.rb test/stale_test.rb.expected

# a test that exits non-zero fails although its output is the snapshot;
# `spin test` read the output and dropped the exit status
printf 'puts "first"\nexit 3\n' > test/status_test.rb
printf 'first\n' > test/status_test.rb.expected
out=$("$SPIN" test status_test.rb 2>&1) && fail "test exiting 3 with the snapshot's output: spin test exited 0"
expect "test (exit status 3)" "0/1 passed" "$(printf '%s\n' "$out" | tail -1)"
case "$out" in *"FAIL status_test.rb (exit status 3)"*) ;; *) fail "exit status 3: no status in the FAIL line" ;; esac
case "$out" in *"--- expected"*) fail "exit status 3: printed a diff of equal output" ;; esac
printf 'puts "second"\nexit 3\n' > test/status_test.rb
out=$("$SPIN" test status_test.rb 2>&1) && fail "test exiting 3 with other output: spin test exited 0"
case "$out" in *"FAIL status_test.rb (exit status 3)"*"--- actual"*) ;; *) fail "exit status 3 with other output: no status or no diff" ;; esac
printf 'puts "first"\n$stdout.flush\nProcess.kill("KILL", Process.pid)\n' > test/status_test.rb
out=$("$SPIN" test status_test.rb 2>&1) && fail "test killed by a signal: spin test exited 0"
# sh runs the test: a shell that forks it exits 137 for the signal
case "$out" in *"FAIL status_test.rb (signal 9)"*|*"FAIL status_test.rb (exit status 137)"*) ;; *) fail "signal 9: no signal in the FAIL line" ;; esac
printf 'puts "first"\nexit 0\n' > test/status_test.rb
expect "test (exit status 0)" "1/1 passed" "$("$SPIN" test status_test.rb 2>&1 | tail -1)"
rm -f test/status_test.rb test/status_test.rb.expected

# a test that exits 77 is skipped: spin test prints the line the test wrote
# after the test name, the summary counts the skip apart, and a skip alone
# leaves the exit status 0
printf 'puts "needs a server"\nexit 77\n' > test/skip_test.rb
printf 'served\n' > test/skip_test.rb.expected
out=$("$SPIN" test skip_test.rb 2>&1) || fail "skip: exited non-zero"
expect "test (skip)" "0/0 passed, 1 skipped" "$(printf '%s\n' "$out" | tail -1)"
case "$out" in *"skip skip_test.rb: needs a server"*) ;; *) fail "skip: no skip line" ;; esac
# with no snapshot, where CRuby exits 77 for the same program
rm -f test/skip_test.rb.expected
out=$("$SPIN" test skip_test.rb 2>&1) || fail "skip with no snapshot: exited non-zero"
expect "test (skip, no snapshot)" "0/0 passed, 1 skipped" "$(printf '%s\n' "$out" | tail -1)"
# --regen leaves the snapshot of a test that CRuby skips as it was
printf 'served\n' > test/skip_test.rb.expected
out=$("$SPIN" test --regen skip_test.rb 2>&1) || fail "regen of a skip: exited non-zero"
expect "regen (skip)" "skip skip_test.rb: needs a server" "$out"
expect "regen (skip) snapshot" "served" "$(cat test/skip_test.rb.expected)"
expect "regen leaves no capture file" "" "$(ls build/test/*.regen 2>/dev/null)"
# --regen stops where the capture file cannot be written: the snapshot is
# kept and the message names the test (a user other than root only)
if [ "$(id -u)" != 0 ]; then
  chmod 555 build/test
  out=$("$SPIN" test --regen skip_test.rb 2>&1) && { chmod 755 build/test; fail "regen with build/test read-only exited 0"; }
  chmod 755 build/test
  case "$out" in *"cannot capture the output of test/skip_test.rb"*) ;; *) fail "regen read-only: got [$out]" ;; esac
  expect "regen read-only snapshot" "served" "$(cat test/skip_test.rb.expected)"
fi
# output of two lines follows the skip line; empty output leaves the reason out
printf 'puts "needs a server"\nputs "found none"\nexit 77\n' > test/skip_test.rb
out=$("$SPIN" test skip_test.rb 2>&1) || fail "skip with two lines: exited non-zero"
case "$out" in *"skip skip_test.rb
needs a server
found none
0/0 passed, 1 skipped") ;; *) fail "skip with two lines: got [$out]" ;; esac
printf 'exit 77\n' > test/skip_test.rb
out=$("$SPIN" test skip_test.rb 2>&1) || fail "skip with empty output: exited non-zero"
case "$out" in *"skip skip_test.rb
0/0 passed, 1 skipped") ;; *) fail "skip with empty output: got [$out]" ;; esac
# a skip beside a failure: the run exits 1 and the ratio leaves the skip out
printf 'puts "second"\n' > test/status_test.rb
printf 'first\n' > test/status_test.rb.expected
out=$("$SPIN" test skip_test.rb status_test.rb 2>&1) && fail "skip beside a failure exited 0"
expect "test (skip beside a failure)" "0/1 passed, 1 skipped" "$(printf '%s\n' "$out" | tail -1)"
rm -f test/skip_test.rb test/skip_test.rb.expected test/status_test.rb test/status_test.rb.expected

# a large test/ directory: enumerating ~60 entries allocates enough to GC
# mid-glob, which swept the unrooted result array (heap corruption before
# any child spawned, #2178)
for i in $(seq 1 60); do printf 'puts 1\n' > "test/gc$i.rb"; done
expect "test (many files)" "1/1 passed" "$("$SPIN" test color_test.rb 2>&1 | tail -1)"
rm -f test/gc*.rb

# --- carried native C (M2): package .c compiled to the shared cache, --link'ed ------
cd "$WORK"
mkdir -p spinel-fast
printf '[package]\nname = "fast"\nsources = ["*.c"]\n' > spinel-fast/spin.toml
cat > spinel-fast/fast.rb <<'EOF'
module Fast
  ffi_func :fast_quad, [:int], :int
end
EOF
cat > spinel-fast/fast_ext.c <<'EOF'
#include <stdint.h>
intptr_t fast_quad(intptr_t x) { return x * 4; }
EOF
cd "$WORK/app"
printf '[package]\nname = "app"\n\n[dependencies]\nansi = { path = "../spinel-ansi" }\ngreet = { git = "file://%s/gitgem" }\nfast = { path = "../spinel-fast" }\n' "$WORK" > spin.toml
printf 'require "ansi"\nrequire "greet"\nrequire "fast"\nputs Ansi.red(Greet.hi("spin"))\nputs Fast.fast_quad(10)\n' > bin/app.rb
OUT=$("$SPIN" run 2>&1)
echo "$OUT" | grep -q "^cc fast/fast_ext.c$" || fail "native compile line missing"
expect "carried-C result" "40" "$(echo "$OUT" | tail -1)"
# second build: object cached, no recompile
"$SPIN" clean >/dev/null
OUT=$("$SPIN" run 2>&1)
echo "$OUT" | grep -q "^cc " && fail "native object not reused from cache"
expect "carried-C cached result" "40" "$(echo "$OUT" | tail -1)"
# touching the .c invalidates the cached object and the app binary
sleep 1
touch ../spinel-fast/fast_ext.c
OUT=$("$SPIN" run 2>&1)
echo "$OUT" | grep -q "^cc fast/fast_ext.c$" || fail "touched .c not recompiled"

# CC is a command line, not a path: a compiler-cache wrapper makes it two words,
# which is what CI and most developer setups pass. The object cache keys its
# directory on the compiler, so the space went straight into a path and the
# unquoted -o argument split at it.
"$SPIN" clean >/dev/null
OUT=$(CC="env ${CC:-cc}" "$SPIN" run 2>&1)
expect "carried-C with a wrapped CC" "40" "$(echo "$OUT" | tail -1)"

# --- one version, two commits: each project keeps its own pin ------------------------
# The caches were named by version alone, so a second project's fetch replaced the first
# one's sources, and its carried C could link the object of the other commit.
(
  cd "$WORK"
  git_c() { git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e "$@"; }
  mkdir twin && cd twin && git init -q
  printf '[package]\nname = "twin"\nversion = "1.0.0"\nsources = ["*.c"]\n' > spin.toml
  printf 'module Twin\n  ffi_func :twin_n, [:int], :int\n  def self.rev = "a"\nend\n' > twin.rb
  printf '#include <stdint.h>\nintptr_t twin_n(intptr_t x) { return x + 1; }\n' > twin_ext.c
  git add . && git_c commit -qm a
  cd "$WORK"
  for app in twin_a twin_b; do
    mkdir -p "$app/bin"
    printf '[package]\nname = "%s"\n\n[dependencies]\ntwin = { git = "file://%s/twin" }\n' "$app" "$WORK" > "$app/spin.toml"
    printf 'require "twin"\nputs "#{Twin.rev} #{Twin.twin_n(10)}"\n' > "$app/bin/$app.rb"
  done
  (cd twin_a && "$SPIN" lock >/dev/null)
  sed 's/"a"/"b"/' twin/twin.rb > twin.tmp && mv twin.tmp twin/twin.rb
  sed 's/x + 1/x + 2/' twin/twin_ext.c > twin.tmp && mv twin.tmp twin/twin_ext.c
  (cd twin && git_c commit -qam b)
  (cd twin_b && "$SPIN" lock >/dev/null)
  expect "the first commit" "a 11" "$(cd twin_a && "$SPIN" run 2>&1 | tail -1)"
  expect "the second commit" "b 12" "$(cd twin_b && "$SPIN" run 2>&1 | tail -1)"
  (cd twin_a && "$SPIN" clean >/dev/null)
  expect "the first commit again, offline" "a 11" "$(cd twin_a && SPIN_OFFLINE=1 "$SPIN" run 2>&1 | tail -1)"
)

# --- a `spinel --emit-rbs` dump in the tree seeds no build -----------------------
# Run at the project root it writes <name>.rbs there, and spin, which seeds the
# build with every .rbs in the tree, built from the compiler's own guess: an
# Array[Integer] parameter that raised on the String a second caller passes.
# The package's own sidecars still seed it: a broken one still stops the build.
(
  cd "$WORK"
  "$SPIN" new sigdump >/dev/null
  cd sigdump
  printf 'def app(o) = o << "!"\np app([1, 2])\np app(+"ok")\n' > bin/sigdump.rb
  mkdir -p build/tool sig/build
  printf 'class (\n' > build/tool/broken.rbs
  FLAGS=$("$SPIN" flags)
  case "$FLAGS" in *--rbs*) fail "sigdump: spin flags picked up build/tool/broken.rbs" ;; esac
  # A real sidecar must not send the extractor back through the project root.
  printf 'class Sig\nend\n' > sig/build/kept.rbs
  FLAGS=$("$SPIN" flags)
  case "$FLAGS" in *--rbs*) ;; *) fail "sigdump: spin flags lost sig/build/kept.rbs" ;; esac
  "$COMPILER" bin/sigdump.rb $FLAGS -o "$WORK/typed" >/dev/null 2>&1 || fail "sigdump: build/ reached through --rbs"
  mkdir -p vendor/private
  chmod 000 vendor/private
  flags_status=0
  "$SPIN" flags >/dev/null || flags_status=$?
  chmod 700 vendor/private
  [ "$flags_status" = 0 ] || fail "sigdump: an unreadable vendor directory stopped discovery"
  # The extractor follows nested directory links. It must still see authored
  # signatures there, without picking up dumps or looping back to build/.
  mkdir -p vendor/pkg "$WORK/linked-sigs"
  ln -s "$WORK/linked-sigs" vendor/pkg/sig
  ln -s ../.. vendor/pkg/back
  printf 'class (\n' > "$WORK/linked-sigs/linked.rbs"
  if "$SPIN" build >"$WORK/linked.err" 2>&1; then fail "sigdump: lost linked signature"; fi
  grep -q 'linked.rbs' "$WORK/linked.err" || fail "sigdump: wrong signature rejected"
  printf 'class Vendor\nend\n' > vendor/pkg/own.rbs
  printf '# Generated by spinel --emit-rbs\nclass (\n' > "$WORK/linked-sigs/linked.rbs"
  "$COMPILER" bin/sigdump.rb --emit-rbs >/dev/null 2>&1 || fail "sigdump: --emit-rbs"
  [ -f sigdump.rbs ] || fail "sigdump: --emit-rbs wrote no sigdump.rbs"
  OUT=$("$SPIN" run 2>"$WORK/sigdump.err" | tail -2 | tr '\n' ' ')
  expect "an --emit-rbs dump seeded the build" '[1, 2, "!"] "ok!" ' "$OUT"
  grep -q "sigdump.rbs is spinel's --emit-rbs output" "$WORK/sigdump.err" || fail "sigdump: the dump left out quietly"
  grep -q "linked.rbs is spinel's --emit-rbs output" "$WORK/sigdump.err" || fail "sigdump: no warning about the linked dump"
  printf 'class (\n' > own.rbs
  if "$SPIN" build >/dev/null 2>&1; then fail "sigdump: an own sidecar beside the dump seeded nothing"; fi
)

# --- gems Bundler installed below the project seed no build ----------------------
# Their signatures describe the CRuby copy of a package, and contradicted the one
# spin.toml names. The project's own still count, also beside them under vendor/.
(
  cd "$WORK"
  "$SPIN" new bundled >/dev/null
  cd bundled
  mkdir -p vendor/bundle/ruby/gems/x/sig vendor/own .bundle gems/y/sig
  printf 'class (\n' > vendor/bundle/ruby/gems/x/sig/x.rbs
  "$SPIN" build >/dev/null 2>&1 || fail "bundled gems: vendor/bundle seeded the build"
  printf 'class (\n' > gems/y/sig/y.rbs
  "$SPIN" clean >/dev/null
  if "$SPIN" build >/dev/null 2>&1; then fail "bundled gems: a sidecar outside the bundle seeded nothing"; fi
  BUNDLE_PATH="$PWD/gems" "$SPIN" build >/dev/null 2>&1 || fail "bundled gems: BUNDLE_PATH seeded the build"
  "$SPIN" clean >/dev/null
  printf -- '---\nBUNDLE_PATH: "gems"\n' > .bundle/config
  "$SPIN" build >/dev/null 2>&1 || fail "bundled gems: the path in .bundle/config seeded the build"
  printf 'class (\n' > vendor/own/own.rbs
  "$SPIN" clean >/dev/null
  if "$SPIN" build >/dev/null 2>&1; then fail "bundled gems: a sidecar beside vendor/bundle seeded nothing"; fi
)

# --- unresolved require is a hard error (spin sets SPINEL_STRICT_REQUIRE) ---------
printf 'require "nosuchgem"\nputs 1\n' > bin/broken.rb
if "$SPIN" build broken >/dev/null 2>"$WORK/gate.err"; then
  fail "unresolved require compiled anyway"
fi
grep -q "nosuchgem" "$WORK/gate.err" || fail "gate error doesn't name the missing gem"
rm -f bin/broken.rb

# --- vendor -> offline, with and without the lock -------------------------------
"$SPIN" vendor >/dev/null
rm -rf "$XDG_CACHE_HOME"
"$SPIN" clean >/dev/null
OUT=$(SPIN_OFFLINE=1 "$SPIN" run 2>&1)
expect "offline (locked, vendored)" "$WANT_OUT
40" "$(echo "$OUT" | tail -2)"
rm -f spin.lock
"$SPIN" clean >/dev/null
OUT=$(SPIN_OFFLINE=1 "$SPIN" run 2>&1)
expect "offline (no lock)" "$WANT_OUT
40" "$(echo "$OUT" | tail -2)"

# --- list / tree -----------------------------------------------------------------
"$SPIN" list | grep -q "^ansi 0.0.0 (path " || fail "spin list lacks the path dep"
"$SPIN" list | grep -q "^greet 0.0.0 (git " || fail "spin list lacks the git dep"
"$SPIN" list --json | grep -q '^\[{"name":"' || fail "spin list --json shape"
"$SPIN" tree | grep -q "^  fast 0.0.0" || fail "spin tree lacks the nested dep line"
"$SPIN" tree --json | grep -q '"deps":\[' || fail "spin tree --json shape"

# --- index (M3): TOML index, MVS selection, search ------------------------------
cd "$WORK"
mkdir hello
cd hello
git init -q
printf '[package]\nname = "hello"\nversion = "1.0.0"\n' > spin.toml
printf 'module Hello\n  def self.greet = "hello v1"\nend\n' > hello.rb
git add spin.toml hello.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v1
SHA1=$(git rev-parse HEAD)
printf '[package]\nname = "hello"\nversion = "1.1.0"\n' > spin.toml
printf 'module Hello\n  def self.greet = "hello v11"\nend\n' > hello.rb
git add spin.toml hello.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v11
SHA2=$(git rev-parse HEAD)
cd "$WORK"
mkdir -p index/packages
cd index
git init -q
printf 'name = "hello"\nrepo = "file://%s/hello"\n\n[[release]]\nversion = "1.0.0"\nref = "%s"\n\n[[release]]\nversion = "1.1.0"\nref = "%s"\n' "$WORK" "$SHA1" "$SHA2" > packages/hello.toml
git add packages
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm seed
cd "$WORK"
export SPIN_INDEX="file://$WORK/index"
"$SPIN" new idxapp >/dev/null
cd idxapp
printf '[package]\nname = "idxapp"\n\n[dependencies]\nhello = ">= 1.0"\n' > spin.toml
printf 'require "hello"\nputs Hello.greet\n' > bin/idxapp.rb
expect "index MVS (lowest satisfying)" "hello v1" "$("$SPIN" run 2>&1 | tail -1)"
"$SPIN" lock >/dev/null
grep -q '^version = "1.0.0"$' spin.lock || fail "index lock lacks the selected version"
grep -q "^ref = \"$SHA1\"$" spin.lock || fail "index lock lacks the release SHA"
printf '[package]\nname = "idxapp"\n\n[dependencies]\nhello = "~> 1.1"\n' > spin.toml
OUT=$("$SPIN" run 2>&1)
echo "$OUT" | grep -q "reselecting 1.1.0" || fail "constraint change didn't reselect"
expect "index reselect" "hello v11" "$(echo "$OUT" | tail -1)"
"$SPIN" search hell | grep -q "^hello 1.1.0 " || fail "spin search misses the gem"
printf '[package]\nname = "idxapp"\n\n[dependencies]\n' > spin.toml
"$SPIN" add hello --version "~> 1.0" >/dev/null
grep -q '^hello = "~> 1.0"$' spin.toml || fail "spin add --version didn't write the constraint"
"$SPIN" lock >/dev/null
"$SPIN" vendor >/dev/null
rm -rf "$XDG_CACHE_HOME/spin/packages" "$XDG_CACHE_HOME"/spin/index*
"$SPIN" clean >/dev/null
expect "index offline (locked, vendored)" "hello v1" "$(SPIN_OFFLINE=1 "$SPIN" run 2>&1 | tail -1)"
unset SPIN_INDEX

# --- index cache per URL: SPIN_INDEX never reads another index's clone ---------
# One cache directory served every URL, so after one index was cloned, setting
# SPIN_INDEX to another read the first -- and `publish --direct` pushed to it.
cd "$WORK"
git clone -q index index2
printf 'name = "hello"\nrepo = "file://%s/hello"\n\n[[release]]\nversion = "1.0.0"\nref = "%s"\n' "$WORK" "$SHA1" > index2/packages/hello.toml
git -C index2 -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qam "1.0.0 only"
export SPIN_INDEX="file://$WORK/index"
"$SPIN" search hell | grep -q "^hello 1.1.0 " || fail "first index not read"
export SPIN_INDEX="file://$WORK/index2"
"$SPIN" search hell | grep -q "^hello 1.0.0 " || fail "SPIN_INDEX switch read the previous index's cache"
export SPIN_INDEX="file://$WORK/index"
"$SPIN" search hell | grep -q "^hello 1.1.0 " || fail "switching SPIN_INDEX back read the other index's cache"
# A cache cloned from another index (one directory used to serve every URL) is
# re-cloned online and refused offline, never read.
IDXC=""
for c in "$XDG_CACHE_HOME"/spin/index*; do
  [ "$(git -C "$c" remote get-url origin)" = "file://$WORK/index" ] && IDXC="$c"
done
[ -n "$IDXC" ] || fail "no cache directory cloned from the index"
rm -rf "$IDXC"
git clone -q "file://$WORK/index2" "$IDXC"
"$SPIN" new offapp >/dev/null
cd offapp
printf '[package]\nname = "offapp"\n\n[dependencies]\nhello = ">= 1.0"\n' > spin.toml
OUT=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1 || true)
echo "$OUT" | grep -q "cached index is file://$WORK/index2" || fail "offline read a foreign cache: $OUT"
"$SPIN" search hell | grep -q "^hello 1.1.0 " || fail "a foreign cache was read, not re-cloned"
cd "$WORK"
unset SPIN_INDEX

# --- publish (M4): validations + --direct into the index -------------------------
export SPIN_INDEX="file://$WORK/index"
git -C "$WORK/index" config receive.denyCurrentBranch updateInstead
cd "$WORK"
"$SPIN" new publib --lib >/dev/null
cd publib
printf '[package]\nname = "publib"\nversion = "0.1.0"\n' > spin.toml
printf 'module Publib\n  def self.hi = "hi"\nend\n' > publib.rb
git init -q
git add spin.toml publib.rb .gitignore
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v1
git init -q --bare "$WORK/publib-remote.git"
git remote add origin "$WORK/publib-remote.git"
git push -q origin HEAD
git fetch -q origin
OUT=$("$SPIN" publish --direct --repo https://example.com/you/spinel-publib 2>&1) \
  && fail "publish without tests must be refused"
echo "$OUT" | grep -q "publish requires tests" || fail "missing-tests message"
# a run in which every test skips returns normally, and is not a pass
printf 'puts "needs a server"\nexit 77\n' > test/skip_only_test.rb
git add test/skip_only_test.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm "a test that skips"
git push -q origin HEAD
git fetch -q origin
OUT=$("$SPIN" publish --direct --repo https://example.com/you/spinel-publib 2>&1) \
  && fail "publish with every test skipped must be refused"
echo "$OUT" | grep -q "every test skipped" || fail "all-skipped message: got [$OUT]"
git rm -q test/skip_only_test.rb
mkdir -p test
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm "drop the skipping test"
git push -q origin HEAD
git fetch -q origin
printf 'require "publib"\nputs Publib.hi\n' > test/hi_test.rb
git add test/hi_test.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm tests
git push -q origin HEAD
git fetch -q origin
expect "publish --direct" "published publib 0.1.0 (direct)" "$("$SPIN" publish --direct --repo https://example.com/you/spinel-publib 2>&1 | tail -1)"
grep -q '^ref = "[0-9a-f]\{40\}"$' "$WORK/index/packages/publib.toml" || fail "published entry lacks a full SHA"
OUT=$("$SPIN" publish --direct --repo https://example.com/you/spinel-publib 2>&1) \
  && fail "duplicate publish must be refused"
echo "$OUT" | grep -q "already in the index" || fail "duplicate message"
# The same version spelled differently is the same version. vcmp pads the
# shorter side with zeros, so "0.1" and "0.1.0" satisfy exactly the same
# constraints; a textual duplicate check let both into the index, and the
# native object cache -- whose directory is the version AS WRITTEN -- then
# split in two. Same shape as "2026.9.8" against "2026.09.08".
sed 's/^version = "0.1.0"$/version = "0.1"/' spin.toml > spin.toml.t && mv spin.toml.t spin.toml
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qam "respell the version"
git push -q origin HEAD
git fetch -q origin
OUT=$("$SPIN" publish --direct --repo https://example.com/you/spinel-publib 2>&1) \
  && fail "a respelled version must be refused as the duplicate it is"
echo "$OUT" | grep -q "which is the same version" || fail "respelled-duplicate message"
sed 's/^version = "0.1"$/version = "0.1.0"/' spin.toml > spin.toml.t && mv spin.toml.t spin.toml
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qam "restore the version"
git push -q origin HEAD
git fetch -q origin
OUT=$("$SPIN" publish --direct --repo https://example.com/other/spinel-publib 2>&1) \
  && fail "same name, different repo must be refused"
echo "$OUT" | grep -q "name policy" || fail "name-policy message"
"$SPIN" search publib | grep -q "^publib 0.1.0 " || fail "published package missing from search"

# --- R8 probes: publish records a pass; resolution warns on recorded fails -------
grep -q '^\[\[probe\]\]$' "$WORK/index/packages/publib.toml" || fail "publish wrote no probe record"
grep -q '^result = "pass"$' "$WORK/index/packages/publib.toml" || fail "probe record isn't a pass"
REV=$(cd "$WORK" && "$(dirname "$SPIN")/spinel" --version | awk '{print $3}' | tr -d '()')
printf '\n[[probe]]\nversion = "0.1.0"\nspinel = "%s"\nresult = "fail"\ndetail = "e2e-injected"\ndate = "2026-01-01"\n' "$REV" >> "$WORK/index/packages/publib.toml"
git -C "$WORK/index" add packages/publib.toml
git -C "$WORK/index" -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm failprobe
cd "$WORK"
"$SPIN" new probeapp >/dev/null
cd probeapp
printf '[package]\nname = "probeapp"\n\n[dependencies]\npublib = "0.1.0"\n' > spin.toml
rm -rf "$XDG_CACHE_HOME"/spin/index*
OUT=$("$SPIN" fetch 2>&1 || true)
echo "$OUT" | grep -q "recorded FAILING with this compiler build" || fail "exact-build fail probe didn't warn"
unset SPIN_INDEX

# --- install: build + copy bin/ onto a prefix, uninstall removes ----------------
cd "$WORK/app"
"$SPIN" install --prefix "$WORK/binhome" >/dev/null
OUT=$("$WORK/binhome/app" | tail -2)
expect "installed binary runs" "$WANT_OUT
40" "$OUT"
"$SPIN" install --uninstall --prefix "$WORK/binhome" >/dev/null
[ -e "$WORK/binhome/app" ] && fail "uninstall left the binary"

# --- [[build]]: declared native build steps (#1820) ------------------------------
# A package vendoring a project with its own build system declares the step;
# it runs at dependent-application build time only (never at fetch), needs
# explicit consent, caches by content key, applies declared patches to a
# scratch copy, and feature-gated entries stay off by default. The same
# package works as the build root (app) and as a path dependency (lib).
export XDG_CONFIG_HOME="$WORK/config"
cd "$WORK"
mkdir -p spinel-mathx/vendor/mx spinel-mathx/patches spinel-mathx/bin
cat > spinel-mathx/spin.toml <<'EOF'
[package]
name = "mathx"
version = "0.1.0"

[[build]]
workdir   = "vendor/mx"
patches   = ["patches/*.patch"]
command   = "${CC:-cc} -O2 -c mx.c -o mx.o && ar rcs libmx.a mx.o"
artifacts = ["libmx.a"]

[[build]]
features  = ["cuda"]
workdir   = "vendor/mx"
command   = "${CC:-cc} -O2 -DCUDA -c mx.c -o mxc.o && ar rcs libmx-cuda.a mxc.o"
artifacts = ["libmx-cuda.a"]

[native]
libs = ["${build.out}/libmx.a", "${build.out}/libmx-cuda.a"]
EOF
printf 'int mx_add(int a, int b) { return a + b; }\n' > spinel-mathx/vendor/mx/mx.c
cat > spinel-mathx/patches/01-bias.patch <<'EOF'
--- a/mx.c
+++ b/mx.c
@@ -1 +1 @@
-int mx_add(int a, int b) { return a + b; }
+int mx_add(int a, int b) { return a + b + 1; }
EOF
printf 'module Mathx\n  ffi_func :mx_add, [:int, :int], :int\nend\n' > spinel-mathx/mathx.rb
printf 'require "mathx"\nputs Mathx.mx_add(20, 21)\n' > spinel-mathx/bin/mxdemo.rb

# app-as-root: unconsented build is refused with instructions
cd spinel-mathx
OUT=$("$SPIN" build 2>&1 </dev/null) && fail "unconsented native build must be refused"
echo "$OUT" | grep -q "declares a native build step" || fail "refusal message"
echo "$OUT" | grep -q "allow-native-build" || fail "refusal hint"
# consented: the patch applied to the scratch copy biases the sum by one
OUT=$("$SPIN" run --allow-native-build 2>&1)
expect "native app-as-root run (patched)" "42" "$(echo "$OUT" | tail -1)"
echo "$OUT" | grep -q '^native mathx:' || fail "native build step didn't run"
# the vendored tree is a read-only input: the patch never touches it
grep -q 'a + b + 1' vendor/mx/mx.c && fail "patch leaked into the vendored tree"
# feature-gated entry stays off by default: only the default artifact exists
N_ART=$(find "$XDG_CACHE_HOME/spin/native" -name 'libmx*.a' | wc -l | tr -d ' ')
expect "feature-gated artifact count" "1" "$N_ART"
# second build reuses the content-keyed cache (no native line)
"$SPIN" clean >/dev/null
OUT=$("$SPIN" run --allow-native-build 2>&1)
echo "$OUT" | grep -q '^native mathx:' && fail "cached native build re-ran"
expect "native cached rerun" "42" "$(echo "$OUT" | tail -1)"
# `spin flags` on a cold cache runs the build step first; its progress, and what the build
# tool prints, stay off stdout, which carries only the one line of flags
rm -rf "$XDG_CACHE_HOME/spin/native"
FLAGS=$("$SPIN" flags --allow-native-build 2>/dev/null)
[ "$(printf '%s' "$FLAGS" | wc -l | tr -d ' ')" = "0" ] || fail "spin flags: native build step leaked onto stdout"
case "$FLAGS" in *"--link "*libmx*) ;; *) fail "spin flags: native artifact missing from [$FLAGS]" ;; esac
# a content change moves the key and rebuilds
printf 'int mx_add(int a, int b) { return a + b; }\nint mx_two(void) { return 2; }\n' > vendor/mx/mx.c
printf -- '--- a/mx.c\n+++ b/mx.c\n@@ -1,2 +1,2 @@\n-int mx_add(int a, int b) { return a + b; }\n+int mx_add(int a, int b) { return a + b + 1; }\n int mx_two(void) { return 2; }\n' > patches/01-bias.patch
OUT=$("$SPIN" run --allow-native-build 2>&1)
echo "$OUT" | grep -q '^native mathx:' || fail "content change didn't rebuild the native step"
expect "native rebuild after change" "42" "$(echo "$OUT" | tail -1)"

# lib case: a consumer app pulls mathx as a path dependency. A fresh cache:
# a cached artifact skips consent by design (the consented command already
# ran on this machine), so refusal is only observable on a cold cache.
export XDG_CACHE_HOME="$WORK/cache-nb"
cd "$WORK"
mkdir -p nbconsumer/bin
printf '[package]\nname = "nbconsumer"\n\n[dependencies]\nmathx = { path = "../spinel-mathx" }\n' > nbconsumer/spin.toml
printf 'require "mathx"\nputs Mathx.mx_add(100, 100)\n' > nbconsumer/bin/app.rb
cd nbconsumer
# fetch never runs a native build (R2: packages compute nothing at fetch)
"$SPIN" fetch >/dev/null 2>&1
# unconsented dependent build is refused; `spin trust` records durable consent
OUT=$("$SPIN" build 2>&1 </dev/null) && fail "unconsented dependent native build must be refused"
"$SPIN" trust mathx | grep -q '^trusted: mathx' || fail "spin trust"
OUT=$("$SPIN" run 2>&1)
expect "native lib-dependency run (patched)" "201" "$(echo "$OUT" | tail -1)"

# consumer-side features: `spin add --features` records the enablement in the
# manifest (cargo-style; the lock stays resolution-only), the gated [[build]]
# entry runs, and its artifact joins the link line.
cd "$WORK"
printf 'int mx_cuda(void) { return 999; }\n' > spinel-mathx/vendor/mx/cuda.c
cat >> spinel-mathx/spin.toml <<'EOF'

[[build]]
features  = ["cuda"]
workdir   = "vendor/mx"
command   = "${CC:-cc} -O2 -c cuda.c -o cuda.o && ar rcs libmx-cu2.a cuda.o"
artifacts = ["libmx-cu2.a"]

[native]
libs = ["${build.out}/libmx.a", "${build.out}/libmx-cuda.a", "${build.out}/libmx-cu2.a"]
EOF
printf 'module Mathx\n  ffi_func :mx_add, [:int, :int], :int\n  ffi_func :mx_cuda, [], :int\nend\n' > spinel-mathx/mathx.rb
mkdir -p featconsumer/bin
printf '[package]\nname = "featconsumer"\n' > featconsumer/spin.toml
printf 'require "mathx"\nputs Mathx.mx_cuda\n' > featconsumer/bin/app.rb
cd featconsumer
"$SPIN" add mathx --path ../spinel-mathx --features cuda >/dev/null
grep -q 'features = \["cuda"\]' spin.toml || fail "spin add --features didn't record the enablement"
OUT=$("$SPIN" run 2>&1)
expect "feature-enabled native run" "999" "$(echo "$OUT" | tail -1)"
find "$XDG_CACHE_HOME/spin/native" -name 'libmx-cuda.a' | grep -q . || fail "enabled feature entry didn't build"

# --- [[build]]: a symlinked workdir must not write through into the target ------
# cp -R of a symlink source copies the LINK: every later step (patch, the
# build command) then runs inside the live tree the link points at (#2180
# destroyed a real checkout's outputs this way). The scratch copy now
# dereferences the workdir operand; the pointed-to tree stays pristine.
cd "$WORK"
mkdir -p symreal spinel-symx/vendor spinel-symx/patches spinel-symx/bin
printf 'int sx_add(int a, int b) { return a + b; }\n' > symreal/sx.c
printf 'PRECIOUS\n' > symreal/prior-output.a
ln -s "$WORK/symreal" spinel-symx/vendor/sx
cat > spinel-symx/spin.toml <<'SYMEOF'
[package]
name = "symx"
version = "0.1.0"

[[build]]
workdir   = "vendor/sx"
patches   = ["patches/*.patch"]
command   = "${CC:-cc} -O2 -c sx.c -o sx.o && ar rcs libsx.a sx.o"
artifacts = ["libsx.a"]

[native]
libs = ["${build.out}/libsx.a"]
SYMEOF
printf -- '--- a/sx.c\n+++ b/sx.c\n@@ -1 +1 @@\n-int sx_add(int a, int b) { return a + b; }\n+int sx_add(int a, int b) { return a + b + 1; }\n' > spinel-symx/patches/01-bias.patch
printf 'module Symx\n  ffi_func :sx_add, [:int, :int], :int\nend\n' > spinel-symx/symx.rb
printf 'require "symx"\nputs Symx.sx_add(20, 21)\n' > spinel-symx/bin/sxdemo.rb
cd spinel-symx
OUT=$("$SPIN" run --allow-native-build 2>&1)
expect "symlinked-workdir native run (patched)" "42" "$(echo "$OUT" | tail -1)"
# the LIVE tree behind the link stays pristine: source unpatched, no build
# droppings (.o/.a/.rej), the prior output intact
grep -q 'a + b + 1' "$WORK/symreal/sx.c" && fail "patch wrote through the symlinked workdir"
[ "$(cat "$WORK/symreal/prior-output.a")" = "PRECIOUS" ] || fail "prior output clobbered through the symlink"
LEFT=$(ls "$WORK/symreal" | sort | tr '\n' ' ')
expect "symlinked tree contents" "prior-output.a sx.c " "$LEFT"

# --- [[build]] mechanics from the guinea-pig report (#1845) ---------------------
# One package exercising: a top-level (non-vendor/) workdir excluded from
# carried-C discovery (its source hard-errors under a bare cc sweep);
# relative-path artifacts (a header staged under inc/); ${build.out} in a
# later entry's command (cross-entry inputs); dot-dir exclusion from the
# content key (a .git in the workdir must not churn the cache); and an
# ffi_lib name satisfied by the --link artifact (no -l against system paths).
cd "$WORK"
mkdir -p spinel-crossx/csrc spinel-crossx/csrc2
cat > spinel-crossx/spin.toml <<'EOF'
[package]
name = "crossx"
version = "0.1.0"

[[build]]
workdir   = "csrc"
command   = "${CC:-cc} -DCXBUILD=1 -O2 -c cx.c -o cx.o && ar rcs libcx.a cx.o && mkdir -p inc && cp cx.h inc/cx.h"
artifacts = ["libcx.a", "inc/cx.h"]
exclude   = ["devout*"]

[[build]]
workdir   = "csrc2"
command   = "${CC:-cc} -DCXBUILD=1 -O2 -I ${build.out}/inc -c cx2.c -o cx2.o && ar rcs libcx2.a cx2.o"
artifacts = ["libcx2.a"]

[native]
libs = ["${build.out}/libcx.a", "${build.out}/libcx2.a"]
EOF
printf '#ifndef CXBUILD\n#error carried-C swept a [[build]] workdir\n#endif\nint cx_val(void) { return 7; }\nlong cx_fsum(const double *d, long n) { return d && n >= 2 ? (long)(d[0] + d[1]) : -1; }\n' > spinel-crossx/csrc/cx.c
printf '#define CX_BONUS 30\n' > spinel-crossx/csrc/cx.h
printf '#ifndef CXBUILD\n#error carried-C swept a [[build]] workdir\n#endif\n#include "cx.h"\nint cx2_val(void) { return CX_BONUS + 5; }\n' > spinel-crossx/csrc2/cx2.c
printf 'module Crossx\n  ffi_lib "cx"\n  ffi_func :cx_val, [], :int\n  ffi_func :cx2_val, [], :int\n  ffi_func :cx_fsum, [:float_array, :int], :int\nend\n' > spinel-crossx/crossx.rb
mkdir -p crossapp/bin
printf '[package]\nname = "crossapp"\n\n[dependencies]\ncrossx = { path = "../spinel-crossx" }\n' > crossapp/spin.toml
printf 'require "crossx"\ndef widen(a)\n  a\nend\nwiden(["x"])\nputs Crossx.cx_fsum(widen([60.5, 4.5]), 2)\nputs Crossx.cx_val + Crossx.cx2_val\n' > crossapp/bin/app.rb
cd crossapp
OUT=$(SPIN_ALLOW_NATIVE_BUILD=1 "$SPIN" run 2>&1)
expect "cross-entry native run" "42" "$(echo "$OUT" | tail -1)"
# a poly-collapsed float array marshals its element data (the :float_array
# twin of the #1855/#1867 int fix; 60.5+4.5=65, NULL would print -1)
echo "$OUT" | grep -q '^65$' || fail "poly-collapsed :float_array marshalled wrong data"
# a .git dropped into the workdir must not move the content key
mkdir -p ../spinel-crossx/csrc/.git
echo junk > ../spinel-crossx/csrc/.git/HEAD
"$SPIN" clean >/dev/null
OUT=$(SPIN_ALLOW_NATIVE_BUILD=1 "$SPIN" run 2>&1)
echo "$OUT" | grep -q '^native crossx:' && fail "VCS metadata churned the native cache key"
expect "dot-dir key stability" "42" "$(echo "$OUT" | tail -1)"
# ...but a SOURCE edit must move the key (the root-prune bug hashed every
# workdir as empty input, so this and the .git test above were
# indistinguishable): a comment appended to cx.c has to trigger a rebuild.
printf '/* key-moving edit */\n' >> ../spinel-crossx/csrc/cx.c
"$SPIN" clean >/dev/null
OUT=$(SPIN_ALLOW_NATIVE_BUILD=1 "$SPIN" run 2>&1)
echo "$OUT" | grep -q '^native crossx:' || fail "source edit did not move the native cache key"
expect "source-edit key movement" "42" "$(echo "$OUT" | tail -1)"
# an `exclude`d glob (a dev tree's build-output dir) must ride neither the
# key nor the scratch copy: dropping junk into it stays a cache hit
mkdir -p ../spinel-crossx/csrc/devout-cuda
echo junk > ../spinel-crossx/csrc/devout-cuda/stale.o
"$SPIN" clean >/dev/null
OUT=$(SPIN_ALLOW_NATIVE_BUILD=1 "$SPIN" run 2>&1)
echo "$OUT" | grep -q '^native crossx:' && fail "excluded glob churned the native cache key"
expect "exclude-glob key stability" "42" "$(echo "$OUT" | tail -1)"
# a [native] libs path no [[build]] entry produces must die loud (a stale
# path otherwise surfaces as undefined symbols at link time)
cp ../spinel-crossx/spin.toml ../spinel-crossx/spin.toml.bak
sed '/^libs/s|libcx2.a"\]|libcx2.a", "${build.out}/libnope.a"]|' ../spinel-crossx/spin.toml.bak > ../spinel-crossx/spin.toml
OUT=$(SPIN_ALLOW_NATIVE_BUILD=1 "$SPIN" run 2>&1) && fail "unproduced [native] libs path did not die"
echo "$OUT" | grep -q 'not produced by any' || fail "unproduced-libs diagnostic missing: $OUT"
mv ../spinel-crossx/spin.toml.bak ../spinel-crossx/spin.toml

# a threaded program takes the package's `_mt` variant: one [[build]] entry
# produces both, `[native] libs` names the plain one, and the compiler prefers
# `<stem>_mt.<ext>` beside every link input (#4032).
cd "$WORK"
mkdir -p spinel-tvar/vendor/tv spinel-tvar/bin
cat > spinel-tvar/spin.toml <<'EOF'
[package]
name = "tvar"
version = "0.1.0"

[[build]]
workdir   = "vendor/tv"
command   = "${CC:-cc} -O2 -c tv.c -o tv.o && ${CC:-cc} -O2 -DSP_THREADS -ftls-model=initial-exec -c tv.c -o tv_mt.o"
artifacts = ["tv.o", "tv_mt.o"]

[native]
libs = ["${build.out}/tv.o"]
EOF
cat > spinel-tvar/vendor/tv/tv.c <<'EOF'
#ifdef SP_THREADS
int tv_variant(void) { return 2; }
#else
int tv_variant(void) { return 1; }
#endif
EOF
printf 'module Tvar
  ffi_func :tv_variant, [], :int
end
' > spinel-tvar/tvar.rb
printf 'require "tvar"
puts Tvar.tv_variant
' > spinel-tvar/bin/plain.rb
printf 'require "tvar"
t = Thread.new { Tvar.tv_variant }
puts t.value
' > spinel-tvar/bin/threaded.rb
cd spinel-tvar
OUT=$("$SPIN" run plain --allow-native-build 2>&1)
expect "native variant: single-threaded takes the plain object" "1" "$(echo "$OUT" | tail -1)"
OUT=$("$SPIN" run threaded --allow-native-build 2>&1)
expect "native variant: threaded takes the _mt object" "2" "$(echo "$OUT" | tail -1)"
# --- `spin flags`: the handoff to a build spin does not drive (#4105) ---------
# spin resolves the dependencies and warms the native cache, then prints the
# flags; whoever is driving the build compiles with them. What it prints has to
# be what `spin build` compiles with, so the check is that a hand-driven
# compile produces the same program -- not that the text matches.
cd "$WORK/app"
rm -rf "$XDG_CACHE_HOME/spin/native"          # cold: `flags` must compile the carried C
FLAGS=$("$SPIN" flags 2>/dev/null)
# One line. A cold cache compiles here, and that progress used to print on
# stdout, which would splice `cc fast/fast_ext.c` into the flag string.
[ "$(printf '%s' "$FLAGS" | wc -l | tr -d ' ')" = "0" ] || fail "spin flags: progress leaked onto stdout"
case "$FLAGS" in
  --strict-require*) ;;
  *) fail "spin flags: does not carry strict require spin build compiles under" ;;
esac
# Absolute throughout: the caller's working directory is its own tree.
case "$FLAGS" in
  *" -I ."*|*" -I ../"*|*" --link ."*|*" --link ../"*)
    fail "spin flags: relative path in [$FLAGS]" ;;
esac
case "$FLAGS" in
  *--link*) ;;
  *) fail "spin flags: carried-C object missing from [$FLAGS]" ;;
esac
SPINEL_BIN=$(dirname "$SPIN")/spinel
"$SPINEL_BIN" $FLAGS bin/app.rb -o "$WORK/handoff" >/dev/null 2>&1 ||
  fail "spin flags: hand-driven compile failed"
expect "spin flags: hand-driven build matches spin build" \
  "$("$SPIN" run 2>&1 | tail -1)" "$("$WORK/handoff" 2>&1 | tail -1)"

# `--deps` names the toolchain files a Makefile must list as prerequisites, or
# its rule answers "up to date" after the compiler changed and the next thing
# run is a binary the old one built (#4386). The runtime archives are in the
# list because a change under lib/ rebuilds them and leaves the compiler
# binary's timestamp alone -- the shape that actually got missed.
DEPS=$("$SPIN" flags --deps 2>&1) || fail "spin flags --deps: exited non-zero"
[ -n "$DEPS" ] || fail "spin flags --deps: printed nothing"
for d in $DEPS; do
  [ -f "$d" ] || fail "spin flags --deps: not a file: $d"
  case "$d" in /*) ;; *) fail "spin flags --deps: relative path: $d" ;; esac
done
case "$DEPS" in
  *spinel*) ;;
  *) fail "spin flags --deps: does not name the compiler [$DEPS]" ;;
esac
case "$DEPS" in
  *libspinel_rt*) ;;
  *) fail "spin flags --deps: does not name a runtime archive [$DEPS]" ;;
esac

# --- carried C is declared, not discovered (#4362) -----------------------------
# `.rb` enters by require-reachability and `.c` used to enter by presence, so an
# application whose repository also holds a C program of its own -- or a scratch
# file an agent left beside the sources -- had its main() compiled into the
# build and collided with the generated one. Nothing is compiled now unless
# [package] sources names it, and what was skipped is reported rather than
# silently dropped.
cd "$WORK"
mkdir -p excl/bin
printf 'puts "excluded ok"\n' > excl/bin/excl.rb
cat > excl/standalone.c <<'EOF'
#include <stdio.h>
int main(void) { puts("a program of my own"); return 0; }
EOF
mkdir -p excl/cbits
printf 'int cbits_unused(void) { return 7; }\n' > excl/cbits/helper.c
cd excl
printf '[package]\nname = "excl"\n' > spin.toml
OUT=$("$SPIN" run 2>&1) || fail "sources: an undeclared main()-bearing .c broke the build"
expect "sources: nothing is carried without a declaration" "excluded ok" "$(echo "$OUT" | tail -1)"
echo "$OUT" | grep -q "standalone.c is not named by \[package\] sources" ||
  fail "sources: the undeclared .c was dropped without saying so"
echo "$OUT" | grep -q "cbits/helper.c is not named by \[package\] sources" ||
  fail "sources: the undeclared .c in a subdirectory was not reported"

# An excluded directory is neither compiled nor reported, written with or
# without a trailing slash.
for ex in cbits cbits/; do
  printf '[package]\nname = "excl"\nexclude = ["%s"]\n' "$ex" > spin.toml
  OUT=$("$SPIN" run 2>&1) || fail "exclude $ex: did not build"
  echo "$OUT" | grep -q "cbits/helper.c" && fail "exclude $ex: the excluded directory's .c was reported"
done
printf '[package]\nname = "excl"\nsources = ["./cbits/*.c"]\nexclude = ["./cbits/helper.c"]\n' > spin.toml
OUT=$("$SPIN" run 2>&1) || fail "exclude ./cbits/helper.c: did not build"
echo "$OUT" | grep -q "^cc .*helper.c$" && fail "exclude ./cbits/helper.c: the excluded source was compiled"
echo "$OUT" | grep -q "matched no .c file" && fail "exclude ./cbits/helper.c: a glob whose matches are all excluded was reported as empty"
# An excluded directory also removes the sources declared under it, and
# leaves a sibling whose name starts with the same letters.
mkdir -p cbits2
printf 'int cbits2_unused(void) { return 8; }\n' > cbits2/other.c
n=0
for ex in cbits cbits/; do
  n=$((n + 1))
  rm -rf build
  printf '[package]\nname = "excl"\nsources = ["cbits/*.c", "cbits2/*.c"]\nexclude = ["%s"]\n' "$ex" > spin.toml
  OUT=$(XDG_CACHE_HOME="$WORK/cache-sibling$n" "$SPIN" run 2>&1) || fail "exclude $ex with sources: did not build"
  echo "$OUT" | grep -q "^cc .*helper.c$" && fail "exclude $ex: a source declared under the excluded directory was compiled"
  echo "$OUT" | grep -q "^cc .*other.c$" || fail "exclude $ex: the sibling directory cbits2 was excluded"
done
rm -rf cbits2

# A glob is allowed -- it is the old behaviour, and the author owns it. What it
# picks up beyond the sources is `exclude`'s job: that field now subtracts from
# what `sources` named rather than from everything present.
printf '[package]\nname = "excl"\nsources = ["*.c", "cbits/*.c"]\nexclude = ["standalone.c"]\n' > spin.toml
OUT=$("$SPIN" run 2>&1) || fail "exclude: subtracting from a glob did not build"
expect "exclude: subtracts from what sources named" "excluded ok" "$(echo "$OUT" | tail -1)"
echo "$OUT" | grep -q "^cc excl/cbits/helper.c$" || fail "sources: the declared .c was not compiled"

# Without the subtraction the scratch program is a declared source again, and
# its main() collides with the generated one exactly as it used to.
printf '[package]\nname = "excl"\nsources = ["*.c", "cbits/*.c"]\n' > spin.toml
"$SPIN" build >/dev/null 2>&1 && fail "sources: a declared main()-bearing .c linked in without complaint"

# A declaration that matches nothing is a typo, and the link error it turns into
# names a symbol rather than the manifest. Say it here.
printf '[package]\nname = "excl"\nsources = ["nosuch/*.c"]\n' > spin.toml
"$SPIN" clean >/dev/null 2>&1
OUT=$("$SPIN" run 2>&1)
echo "$OUT" | grep -q 'sources entry "nosuch/\*.c" matched no .c file' ||
  fail "sources: a glob matching nothing was not reported"

# --- emitting C over a source spinel did not write is refused (#4362) ---------
# The destructive half of the same problem: `spinel app.rb -c -o sp_json.c`
# inside a package replaces the source with a translation unit, and nothing
# downstream can undo it -- the skip rule below can only say the file is gone.
# Re-emitting over spinel's own output is the ordinary case and stays allowed.
cd "$WORK"
mkdir -p ovw
printf 'puts "ovw ok"\n' > ovw/app.rb
printf 'int mine(void) { return 7; }\n' > ovw/mine.c
cd ovw
"$(dirname "$SPIN")/spinel" app.rb -c -o mine.c >/dev/null 2>&1 && fail "overwrite: emitted over a hand-written source"
expect "overwrite: the source survives" "int mine(void) { return 7; }" "$(cat mine.c)"
"$(dirname "$SPIN")/spinel" app.rb -c -o gen.c >/dev/null 2>&1 || fail "overwrite: a fresh path was refused"
"$(dirname "$SPIN")/spinel" app.rb -c -o gen.c >/dev/null 2>&1 || fail "overwrite: re-emitting over our own output was refused"
"$(dirname "$SPIN")/spinel" app.rb -c -o mine.c --force >/dev/null 2>&1 || fail "overwrite: --force was refused"
case "$(head -1 mine.c)" in
  "/* Generated by Spinel AOT compiler */") : ;;
  *) fail "overwrite: --force did not write" ;;
esac

# --- spinel's own output in the tree is skipped, and said out loud (#4362) -----
# `spinel foo.rb -c -o out.c` inside the package leaves a .c that defines
# main() and, through the internal header, the runtime's non-static surface:
# compiling it buries the build in multiple-definition lines that name symbols
# rather than the file. It is never carried C, so it is left out -- but named
# on stderr, since it may be sitting on top of a source it overwrote.
cd "$WORK"
mkdir -p emitted/bin
printf '[package]\nname = "emitted"\nsources = ["real.c"]\n' > emitted/spin.toml
printf 'puts "emitted ok"\n' > emitted/bin/emitted.rb
cat > emitted/real.c <<'EOF'
#include "spinel/runtime.h"
sp_int sp_emitted_real(void) { return 7; }
EOF
cd emitted
"$(dirname "$SPIN")/spinel" bin/emitted.rb -c -o stray.c >/dev/null 2>&1
# the FIRST build: a second one answers "up to date" without walking the tree,
# so the report would not be reached and the check would pass on nothing
case "$("$SPIN" build 2>&1)" in
  *"emitted/stray.c is spinel's own output"*) : ;;
  *) fail "emitted C: skipped without saying so" ;;
esac
expect "emitted C: the build still runs" "emitted ok" "$("$SPIN" run 2>&1 | tail -1)"

# --- carried C in a subdirectory must not collide with one at the root --------
# The cache named each object after the source's relative path with "/" mapped
# to "_", which is not injective: `a/util.c` and `a_util.c` both asked for
# `a_util.o`, the second compile overwrote the first, and the link then wanted
# a symbol whose object had been replaced. Nothing was said at any point. The
# cache mirrors the tree instead, where a directory cannot collide with a file.
cd "$WORK"
mkdir -p spinel-ocol/a ocolapp/bin
printf '[package]\nname = "ocol"\nsources = ["a_util.c", "a/util.c"]\n' > spinel-ocol/spin.toml
cat > spinel-ocol/ocol.rb <<'EOF'
module Ocol
  native_lib "ocol"
  native_func :flat, [], :int, "sp_ocol_flat_one"
  native_func :nested, [], :int, "sp_ocol_nested_two"
end
EOF
cat > spinel-ocol/a_util.c <<'EOF'
#include "spinel/runtime.h"
sp_int sp_ocol_flat_one(void) { return 1; }
EOF
cat > spinel-ocol/a/util.c <<'EOF'
#include "spinel/runtime.h"
sp_int sp_ocol_nested_two(void) { return 2; }
EOF
printf '[package]\nname = "ocolapp"\n\n[dependencies]\nocol = { path = "../spinel-ocol" }\n' > ocolapp/spin.toml
printf 'require "ocol"\nputs Ocol.flat\nputs Ocol.nested\n' > ocolapp/bin/ocolapp.rb
cd "$WORK/ocolapp"
expect "object cache: a/util.c and a_util.c both survive" "2" "$(SPIN_NO_NATIVE_CACHE=1 "$SPIN" run 2>&1 | tail -1)"

# --- the runtime headers when spin and the compiler are not co-located (#4115) -
# `spin install` puts spin in ~/.local/bin with no spinel beside it, and package
# C includes "spinel/runtime.h". spin gave up locating the headers the moment
# the compiler came from PATH, so -I <spinel>/lib vanished and every package
# carrying C failed on a missing runtime.h -- while the same package built fine
# from a tree where the two sat together.
cd "$WORK"
mkdir -p lonely/bin
cp "$SPIN" lonely/bin/spin                     # spin alone; no spinel beside it
cd "$WORK/app"
OUT=$(PATH="$(dirname "$SPIN"):$PATH" SPIN_NO_NATIVE_CACHE=1 "$WORK/lonely/bin/spin" flags 2>&1) || true
case "$OUT" in
  *"runtime.h"*|*"native compile failed"*)
    fail "headers not found when spin is not beside the compiler: [$OUT]" ;;
esac
case "$OUT" in
  *--link*) ;;
  *) fail "PATH-resolved compiler: carried C did not build [$OUT]" ;;
esac

# ... and through a SYMLINK, which is what `spin install` leaves behind: a link
# in ~/.local/bin pointing into the install tree, with no lib beside the link.
# PATH hands back the link itself, so the walk for the headers started from the
# wrong parent and found nothing (#4126).
#
# The package has to include "spinel/runtime.h" for this to test anything --
# the carried C above includes only <stdint.h>, so it compiles with or without
# the runtime include path, and a check written against it passes either way.
cd "$WORK"
mkdir -p spinel-rthdr linked/bin
printf '[package]\nname = "rthdr"\nsources = ["sp_rthdr.c"]\n' > spinel-rthdr/spin.toml
cat > spinel-rthdr/rthdr.rb <<'EOF'
module Rthdr
  native_lib "rthdr"
  native_func :len2, [:string], :int, "sp_rthdr_len2"
end
EOF
cat > spinel-rthdr/sp_rthdr.c <<'EOF'
#include "spinel/runtime.h"
sp_int sp_rthdr_len2(const char *s) { return (sp_int)sp_str_byte_len(s) * 2; }
EOF
ln -sf "$SPIN" linked/bin/spin
ln -sf "$(dirname "$SPIN")/spinel" linked/bin/spinel
[ -f "$(dirname "$SPIN")/spinel_rbs_extract" ] && ln -sf "$(dirname "$SPIN")/spinel_rbs_extract" linked/bin/spinel_rbs_extract
mkdir -p rtapp/bin
printf '[package]\nname = "rtapp"\n\n[dependencies]\nrthdr = { path = "../spinel-rthdr" }\n' > rtapp/spin.toml
printf 'require "rthdr"\nputs Rthdr.len2("abc")\n' > rtapp/bin/rtapp.rb
cd "$WORK/rtapp"
# SPIN_NO_NATIVE_CACHE, or a cached object is reused and nothing is compiled --
# exactly the masking #4115 complained about, and it made this check pass
# against the bug the first time it was written.
# `|| true`: spin exits non-zero when the compile fails, and under set -e the
# assignment itself would then end the script before the check below could
# say what went wrong -- a reproduction that dies silently.
OUT=$(PATH="$WORK/linked/bin:$PATH" SPIN_NO_NATIVE_CACHE=1 spin flags 2>&1) || true
case "$OUT" in
  *"runtime.h"*|*"native compile failed"*)
    fail "runtime headers not found through a symlinked install: [$OUT]" ;;
esac
expect "symlinked install builds and runs" "6" \
  "$(PATH="$WORK/linked/bin:$PATH" spin run 2>&1 | tail -1)"
cd "$WORK/app"

# --- a native_method returning bytes copies the count, not up to a NUL --------
# A `:cbinstr` return is a borrowed buffer holding raw BYTES, and the callee
# publishes how many in sp_ffi_bin_len. The native_func arm copied that count;
# the native_method arm copied the result as an ordinary C string, so the bytes
# stopped at the first NUL and nothing was reported -- the method answered a
# shorter, valid String. A PNG came back as the 8 bytes of its signature
# (#4821). Both bindings of the same C function are checked here, because the
# two paths answering differently is the whole bug.
cd "$WORK"
rm -rf spinel-binpkg binapp
mkdir -p spinel-binpkg binapp/bin
printf '[package]\nname = "binpkg"\nsources = ["bin.c"]\n' > spinel-binpkg/spin.toml
cat > spinel-binpkg/binpkg.rb <<'EOF'
module BinPackage
  native_struct "Bin", "sp_Bin"
  native_new [], "sp_Bin_new"
  native_method :bytes, [], :cbinstr, "sp_Bin_bytes"
  native_func :bytes, [], :cbinstr, "sp_bin_bytes"
end
EOF
cat > spinel-binpkg/bin.c <<'EOF'
#include "spinel/runtime.h"
typedef struct sp_Bin_s { sp_int cls_id; } sp_Bin;
sp_Bin *sp_Bin_new(sp_int cls_id) { sp_Bin *s = sp_gc_alloc(sizeof(sp_Bin), NULL, NULL); s->cls_id = cls_id; return s; }
static const char bin_bytes[4] = { 'a', 0, 'b', 'c' };
const char *sp_Bin_bytes(sp_Bin *self) { (void)self; sp_ffi_bin_len = 4; return bin_bytes; }
const char *sp_bin_bytes(void) { sp_ffi_bin_len = 4; return bin_bytes; }
EOF
printf '[package]\nname = "binapp"\n\n[dependencies]\nbinpkg = { path = "../spinel-binpkg" }\n' > binapp/spin.toml
printf 'require "binpkg"\nputs Bin.new.bytes.bytesize\nputs BinPackage.bytes.bytesize\n' > binapp/bin/binapp.rb
cd "$WORK/binapp"
expect "native_method :cbinstr keeps the bytes past a NUL" "4 4" \
  "$("$SPIN" run 2>&1 | tail -2 | tr '\n' ' ' | sed 's/ $//')"
cd "$WORK/app"

# --- the native cache is relocatable and skippable (#4115) --------------------
# A run behaves differently depending on whether an object is already cached,
# which is what you least want while working out why a build differs.
rm -rf "$WORK/ncache"
OUT=$(SPIN_NATIVE_CACHE="$WORK/ncache" "$SPIN" flags 2>/dev/null)
case "$OUT" in
  *"$WORK/ncache"*) ;;
  *) fail "SPIN_NATIVE_CACHE ignored: [$OUT]" ;;
esac
# Cached: the second run compiles nothing. Not cached: it compiles again.
CC1=$(SPIN_NATIVE_CACHE="$WORK/ncache" "$SPIN" flags 2>&1 >/dev/null | grep -c "^cc " || true)
expect "native cache reused on the second run" "0" "$CC1"
CC2=$(SPIN_NATIVE_CACHE="$WORK/ncache" SPIN_NO_NATIVE_CACHE=1 "$SPIN" flags 2>&1 >/dev/null | grep -c "^cc " || true)
[ "$CC2" -ge 1 ] || fail "SPIN_NO_NATIVE_CACHE did not force a rebuild"

# --- the build-failed hint belongs to one failure, not to all of them (#4136) -
# `spin add <name>` fixes an unresolved require and nothing else, so pointing
# at it after a parse error is the last line the reader sees pointing away from
# the fix.
cd "$WORK"
mkdir -p hintprj/bin
cd hintprj
"$SPIN" init >/dev/null 2>&1
printf 'def f(\nputs 1\n' > bin/hintprj.rb
OUT=$("$SPIN" build 2>&1) || true
case "$OUT" in
  *"spin add"*) fail "parse error got the unresolved-require hint: [$OUT]" ;;
esac
case "$OUT" in
  *"build failed"*) ;;
  *) fail "parse error did not report a build failure: [$OUT]" ;;
esac
printf 'require "nosuchlib_e2e"\nputs 1\n' > bin/hintprj.rb
OUT=$("$SPIN" build 2>&1) || true
case "$OUT" in
  *"spin add"*) ;;
  *) fail "unresolved require lost its hint: [$OUT]" ;;
esac
# The compiler's own diagnostics still reach the user either way.
case "$OUT" in
  *"cannot load such file"*) ;;
  *) fail "compiler stderr not replayed: [$OUT]" ;;
esac
printf 'puts 42\n' > bin/hintprj.rb
expect "a good build still runs" "42" "$("$SPIN" run 2>&1 | tail -1)"

# --- spin ext: scaffold, build, differential (skips without ruby.h) -----------
cd "$WORK"
if command -v ruby >/dev/null 2>&1 && [ -f "$(ruby -e 'puts RbConfig::CONFIG["rubyhdrdir"]' 2>/dev/null)/ruby.h" ]; then
  "$SPIN" ext new fastx >/dev/null || fail "ext new"
  cd fastx
  expect "ext kernel runs as plain Ruby" "42" "$(ruby lib/fastx/kernel.rb 2>&1 | tail -1)"
  "$SPIN" ext build >/dev/null 2>&1 || fail "ext build"
  [ -f ext/fastx/fastx.c ] || fail "ext build: no kernel C"
  [ -f ext/fastx/fastx.h ] || fail "ext build: no header contract"
  [ -f ext/fastx/fastx_ext.c ] || fail "ext build: no shim"
  [ -f ext/fastx/sp_gc.c ] || fail "ext build: runtime not vendored"
  OUT=$("$SPIN" ext test 2>&1 | tail -1)
  case "$OUT" in
    *"3/3 match"*) ;;
    *) fail "ext test differential: [$OUT]" ;;
  esac
  # the differential compares against the compiled extension: a kernel edited
  # after the build diverges from it
  cp lib/fastx/kernel.rb kernel.rb.orig
  sed 's/n \* 2/n * 3/' kernel.rb.orig > lib/fastx/kernel.rb
  OUT=$("$SPIN" ext test 2>&1) || true
  case "$OUT" in
    *"2 case(s) diverge"*) ;;
    *) fail "ext test did not load the compiled extension: [$OUT]" ;;
  esac
  mv kernel.rb.orig lib/fastx/kernel.rb
  expect "ext loader finds the built extension" "24 1" \
    "$(ruby -I build/ext -I lib -e 'require "fastx"; puts "#{Fastx.double(12)} #{$LOADED_FEATURES.grep(/fastx\/fastx\./).size}"' 2>&1 | tail -1)"
  # spin found through PATH (argv[0] is the bare name) vendors the runtime too
  cd "$WORK"
  ( PATH="$(dirname "$SPIN"):$PATH"; spin ext new pathx >/dev/null && cd pathx && spin ext build >/dev/null 2>&1 ) ||
    fail "ext build through PATH"
  [ -f pathx/ext/pathx/spinel_rt.h ] || fail "ext build through PATH: runtime not vendored"
  # a header-only SPINEL_HDR_DIR has no runtime sources to vendor: refused
  mkdir -p hdronly && cp pathx/ext/pathx/spinel_rt.h hdronly/
  ( cd pathx && SPINEL_HDR_DIR="$WORK/hdronly" "$SPIN" ext build >/dev/null 2>&1 ) &&
    fail "ext build vendored from a header-only SPINEL_HDR_DIR"
  cd fastx
  # the loader falls back to the plain kernel when no extension is built
  expect "ext fallback require" "24" "$(ruby -I lib -e 'require "fastx"; puts Fastx.double(12)' 2>&1 | tail -1)"
else
  echo "spin-e2e: ext case skipped (no ruby.h)"
fi

# --- spin pack: a directory that builds from C alone --------------------------
# The claim `spin pack` makes is that the recipient needs a C compiler and make
# and nothing else, so the check is to BUILD it that way and compare answers --
# not to look at the Makefile. The program uses threads and a bundled native
# package on purpose: those are what make the pack more than a copy, since the
# threaded runtime needs -DSP_THREADS to reach the runtime sources as well as
# the generated TU, and a package travels as source rather than as the object
# built for the packer's platform. The dependency with carried C (spinel-fast,
# from the M2 case above) is the other kind of native package: a bundled one
# compiles beside its source, a dependency compiles into the shared cache, and
# the pack has to find the source of each.
# A dependency whose C is laid out like a vendored library travels in its own
# tree: a source in a subdirectory that includes a header and an `.inc` table
# from the package root (`spin build` compiles with -I at the root), and a
# source whose basename another dependency also uses -- flattened into one
# native/ directory, the two `fast_ext.c` were one file.
cd "$WORK"
mkdir -p spinel-deep/src spinel-deep/inc
printf '[package]\nname = "deep"\nsources = ["src/*.c"]\n' > spinel-deep/spin.toml
printf 'module Deep\n  ffi_func :deep_triple, [:int], :int\nend\n' > spinel-deep/deep.rb
printf '#define DEEP_FACTOR 3\n' > spinel-deep/inc/deep.h
printf 'DEEP_FACTOR\n' > spinel-deep/inc/factor.inc
cat > spinel-deep/src/fast_ext.c <<'CEOF'
#include <stdint.h>
#include "inc/deep.h"
intptr_t deep_triple(intptr_t x) { return x * (
#include "inc/factor.inc"
); }
CEOF
"$SPIN" new packer >/dev/null || fail "pack: new"
cd packer
printf '[package]\nname = "packer"\n\n[dependencies]\nfast = { path = "../spinel-fast" }\ndeep = { path = "../spinel-deep" }\n' > spin.toml
cat > bin/packer.rb <<'RBEOF'
require "json"
require "fast"
require "deep"
ths = (0...4).map { |i| Thread.new(i) { |n| n * 10 } }
puts "threads #{ths.map(&:value).inspect}"
puts "json #{JSON.generate({ "a" => 1, "b" => [2, 3] })} fast #{Fast.fast_quad(10)} deep #{Deep.deep_triple(10)} crypt #{"spin".crypt("ab")}"
RBEOF
REF=$("$SPIN" run 2>&1 | tail -2 | tr '\n' '|')
"$SPIN" pack >/dev/null 2>&1 || fail "pack: spin pack"
[ -f build/pack/packer/Makefile ] || fail "pack: no Makefile"
[ -f build/pack/packer/src/packer.c ] || fail "pack: no generated C"
[ -f build/pack/packer/lib/sp_gc.c ] || fail "pack: no runtime source"
[ -f build/pack/packer/lib/spinel/runtime.h ] || fail "pack: no package ABI header"
[ -f build/pack/packer/native/sp_json.c ] || fail "pack: native package not carried as source"
[ -f build/pack/packer/native/fast/fast_ext.c ] || fail "pack: dependency's native C not carried as source"
[ -f build/pack/packer/native/deep/src/fast_ext.c ] || fail "pack: a dependency's tree not mirrored"
[ -f build/pack/packer/native/deep/inc/factor.inc ] || fail "pack: a dependency's .inc not carried"
grep -q -- "-DSP_THREADS" build/pack/packer/Makefile || fail "pack: threaded program without -DSP_THREADS"
grep -q -- "-lpthread" build/pack/packer/Makefile || fail "pack: threaded program without -lpthread"
# -lcrypt is the recipient's platform's to decide (glibc ships it, Darwin does
# not), so it must not be baked from the packer's: the Makefile carries the
# uname conditional, and the program's String#crypt above links through it.
grep -q -- "^LIBS ?=.*-lcrypt" build/pack/packer/Makefile && fail "pack: -lcrypt baked from the packer's platform"
grep -q -- "uname -s" build/pack/packer/Makefile || fail "pack: Makefile does not decide -lcrypt by platform"
# What the pack must NOT carry: how THIS build was run. The compiler reports
# ingredients, not a command line, so the packer's optimisation level, its
# warning policy, its diagnostic formatting and its linker's spelling of
# section GC stay behind. These reached the recipient's Makefile when the pack
# was derived from `--print-cc`, and an unfamiliar compiler rejects them.
for host_flag in -Werror= -fmax-errors -fno-show-column -fno-diagnostics-show-caret -fno-caret-diagnostics --gc-sections -dead_strip -ffunction-sections; do
  grep -q -- "$host_flag" build/pack/packer/Makefile && \
    fail "pack: Makefile carries the packer's own $host_flag"
done
# the build itself, with PATH holding no spinel and no spin
# (GNU make: a BSD's make is gmake)
GMAKE=make; command -v gmake >/dev/null 2>&1 && GMAKE=gmake
( cd build/pack/packer && $GMAKE -j4 >/dev/null 2>&1 ) || fail "pack: make in the pack"
OUT=$( cd build/pack/packer && ./packer 2>&1 | tail -2 | tr '\n' '|' )
expect "pack builds from C alone and answers the same" "$REF" "$OUT"

# The recipient's compiler is theirs to choose -- the reason the report names
# no cc at all. Prove the Makefile actually routes through $(CC) rather than
# naming one: build again through a wrapper and check the wrapper ran. A
# wrapper is the portable version of this test; asserting on `clang` would
# only run where clang happens to be installed.
cat > "$WORK/wrapcc" <<WRAPEOF
#!/bin/sh
echo used >> "$WORK/wrapcc.log"
exec ${CC:-cc} "\$@"
WRAPEOF
chmod +x "$WORK/wrapcc"
rm -f "$WORK/wrapcc.log"
( cd build/pack/packer && $GMAKE clean >/dev/null 2>&1 && $GMAKE -j4 CC="$WORK/wrapcc" >/dev/null 2>&1 ) || \
  fail "pack: make CC=<other compiler> in the pack"
[ -s "$WORK/wrapcc.log" ] || fail "pack: Makefile ignored CC"
OUT2=$( cd build/pack/packer && ./packer 2>&1 | tail -2 | tr '\n' '|' )
expect "pack honours CC and answers the same" "$REF" "$OUT2"

# A cross build for a target without pthread. The host has it; the recipient's
# $(CC) may not, and the packer cannot know. This "device" toolchain has no
# <pthread.h> and refuses -pthread/-lpthread. The threaded pack above must stop
# at make's first line with the reason, not forty files in on the header;
# a pack of a program without threads must build and run with the same cc,
# since the single-threaded runtime needs no pthread at all.
mkdir -p "$WORK/nopt/inc"
printf '#error "no pthread on this target"\n' > "$WORK/nopt/inc/pthread.h"
cat > "$WORK/nopt/cc" <<NOPTEOF
#!/bin/sh
for a in "\$@"; do case "\$a" in -lpthread|-pthread) echo "nopthread-cc: unknown option \$a" >&2; exit 1;; esac; done
exec ${CC:-cc} -I"$WORK/nopt/inc" "\$@"
NOPTEOF
chmod +x "$WORK/nopt/cc"
NOPT_OUT=$( cd build/pack/packer && $GMAKE clean >/dev/null 2>&1; $GMAKE -j4 CC="$WORK/nopt/cc" 2>&1 || true )
case "$NOPT_OUT" in
  *"uses Thread"*"has no pthread"*) ;;
  *) fail "pack: a threaded pack on a target without pthread did not name the reason: $NOPT_OUT" ;;
esac
cd "$WORK"
"$SPIN" new plainpack >/dev/null || fail "pack: new plainpack"
cd plainpack
printf 'puts "plain #{[1, 2, 3].sum}"\n' > bin/plainpack.rb
"$SPIN" pack >/dev/null 2>&1 || fail "pack: spin pack plainpack"
grep -q "SP_PTHREAD" build/pack/plainpack/Makefile && fail "pack: an unthreaded pack carries the pthread probe"
( cd build/pack/plainpack && $GMAKE -j4 CC="$WORK/nopt/cc" >/dev/null 2>&1 ) || \
  fail "pack: an unthreaded pack did not build on a target without pthread"
expect "an unthreaded pack runs on a target without pthread" "plain 6" "$( cd build/pack/plainpack && ./plainpack 2>&1 )"

# Packing two executables of a package with carried C skips build/ and
# vendor/packages/ while keeping the package's own vendor/ headers.
cd "$WORK"
mkdir -p twinpack/native twinpack/vendor/lib twinpack/vendor/packages/foreign-0.1.0 twinpack/bin
printf '[package]\nname = "twinpack"\nversion = "0.1.0"\nsources = ["native/*.c"]\n' > twinpack/spin.toml
printf '#define VLIB_MUL 4\n' > twinpack/vendor/lib/vlib.h
printf '#error "vendored spin package header leaked into native tree"\n' > twinpack/vendor/packages/foreign-0.1.0/foreign.h
printf '#include <stdint.h>\nintptr_t twin_quad(intptr_t x);\n' > twinpack/native/quad.h
printf '#include "quad.h"\n#include "vendor/lib/vlib.h"\nintptr_t twin_quad(intptr_t x) { return x * VLIB_MUL; }\n' > twinpack/native/quad.c
printf 'module TwinQuad\n  ffi_func :twin_quad, [:int], :int\nend\nputs TwinQuad.twin_quad(5)\n' > twinpack/bin/one.rb
cp twinpack/bin/one.rb twinpack/bin/two.rb
cd twinpack
"$SPIN" build >/dev/null 2>&1 || fail "pack: twinpack build"
"$SPIN" pack one >/dev/null 2>&1 || fail "pack: twinpack pack one (1)"
"$SPIN" pack two >/dev/null 2>&1 || fail "pack: twinpack pack two"
"$SPIN" pack one >/dev/null 2>&1 || fail "pack: twinpack pack one (2)"
expect "twinpack does not nest earlier packs" "1" "$(find build/pack/one -name quad.h | wc -l | tr -d ' ')"
[ -f build/pack/one/native/twinpack/vendor/lib/vlib.h ] || fail "pack: twinpack lost vendor/lib header"
[ ! -e build/pack/one/native/twinpack/vendor/packages ] || fail "pack: twinpack copied vendor/packages"
( cd build/pack/one && $GMAKE -j4 >/dev/null 2>&1 ) || fail "pack: make in twinpack/one"
expect "twinpack packed binary runs" "20" "$( cd build/pack/one && ./one 2>&1 )"

# A package's own root comes ahead of the runtime's -Ilib/regexp/shim in
# `spin pack`'s Makefile, the order `spin build` uses, so a package header
# named mruby.h is not shadowed by lib/regexp/shim/mruby.h.
cd "$WORK"
mkdir -p mhpack/src mhpack/bin
printf '[package]\nname = "mhpack"\nversion = "0.1.0"\nsources = ["src/*.c"]\n' > mhpack/spin.toml
printf '#define MH_OWN 1\nint mh_answer(void);\n' > mhpack/mruby.h
cat > mhpack/src/core.c <<'MHEOF'
#include <mruby.h>
#ifndef MH_OWN
#error "found runtime shim mruby.h instead of package's own"
#endif
int mh_answer(void) { return 42; }
MHEOF
printf 'module MH\n  ffi_func :mh_answer, [], :int\nend\nputs MH.mh_answer\n' > mhpack/bin/mhpack.rb
cd mhpack
expect "mhpack runs under spin run" "42" "$("$SPIN" run 2>&1 | tail -1)"
"$SPIN" pack >/dev/null 2>&1 || fail "pack: spin pack mhpack"
( cd build/pack/mhpack && $GMAKE -j4 >/dev/null 2>&1 ) || fail "pack: make in mhpack (package -I shadowed by runtime shim)"
expect "mhpack builds from pack with its own mruby.h" "42" "$( cd build/pack/mhpack && ./mhpack 2>&1 )"

# A package's C can include headers from its direct and transitive
# dependencies (including a header-only transitive dependency: b -> a -> hdr),
# under `spin build` and inside `spin pack`; editing or deleting a dependency
# header recompiles the dependent object while a warm second run reuses the cache.
cd "$WORK"
mkdir -p dep_hdr dep_a/src dep_b/src dep_b/bin
printf '[package]\nname = "hdr"\nversion = "0.1.0"\n' > dep_hdr/spin.toml
printf '#define HDR_EXTRA 100\n' > dep_hdr/extra.h
sleep 1.1
printf '#define HDR_BIAS 2\n' > dep_hdr/hdr_bias.h
printf 'module Hdr\nend\n' > dep_hdr/hdr.rb
cat > dep_a/spin.toml <<'DEPAEOF'
[package]
name = "a"
version = "0.1.0"
sources = ["src/*.c"]

[dependencies]
hdr = { path = "../dep_hdr" }
DEPAEOF
printf 'int a_twice(int x);\n' > dep_a/a_core.h
printf '#include "a_core.h"\nint a_twice(int x) { return 2 * x; }\n' > dep_a/src/a_core.c
printf 'module A\n  ffi_func :a_twice, [:int], :int\nend\n' > dep_a/a.rb
cat > dep_b/spin.toml <<'DEPBEOF'
[package]
name = "b"
version = "0.1.0"
sources = ["src/*.c"]

[dependencies]
a = { path = "../dep_a" }
DEPBEOF
cat > dep_b/src/b_core.c <<'DEPBCEOF'
#include <a_core.h>
#include <hdr_bias.h>
#if defined(__has_include)
# if __has_include(<extra.h>)
#  include <extra.h>
# endif
#endif
#ifndef HDR_EXTRA
# define HDR_EXTRA 0
#endif
int b_calc(int x) { return a_twice(a_twice(x)) + HDR_BIAS + HDR_EXTRA; }
DEPBCEOF
printf 'require "a"\nmodule B\n  ffi_func :b_calc, [:int], :int\nend\nputs B.b_calc(10)\n' > dep_b/bin/b.rb
cd dep_b
expect "package C includes direct and transitive dependency headers" "142" "$("$SPIN" run 2>&1 | tail -1)"
expect "warm run reuses cached dependent C object" "0" "$("$SPIN" flags 2>&1 >/dev/null | grep -c '^cc ' || true)"
printf '#define HDR_BIAS 5\n' > ../dep_hdr/hdr_bias.h
expect "editing a transitive dependency header recompiles dependent C" "145" "$("$SPIN" run 2>&1 | tail -1)"
# (past the second the executable was made in: it is up to date by the files left)
sleep 1.1
rm -f ../dep_hdr/extra.h
expect "deleting an older dependency header recompiles dependent C" "45" "$("$SPIN" run 2>&1 | tail -1)"
"$SPIN" pack >/dev/null 2>&1 || fail "pack: spin pack dep_b"
( cd build/pack/b && $GMAKE -j4 >/dev/null 2>&1 ) || fail "pack: make in dep_b with transitive dependency headers"
expect "packed binary with transitive dependency headers runs" "45" "$( cd build/pack/b && ./b 2>&1 )"

# --- `spin build` (which always passes --strict-require) does not refuse a
# `Kernel.require` written in the RUBY_ENGINE branch spinel never takes. The
# textual require resolver has treated `Kernel.require`/`::Kernel.require` as
# the bare require since 0c0f61fff, but the dead-branch require skip only
# matched the literal bare form, so under the gate a require that never runs
# was fetched and refused as missing (spinel-sqlite v0.1.0's CRuby backend
# writes exactly this, following docs/require.md's own advice). ----------------
cd "$WORK"
"$SPIN" new reqgate >/dev/null || fail "reqgate: new reqgate"
cd reqgate
cat > bin/reqgate.rb <<'REQGATEEOF'
if RUBY_ENGINE == "spinel"
  puts "spinel"
else
  gem "sqlite3"
  Kernel.require "sqlite3"
  puts "cruby"
end
REQGATEEOF
"$SPIN" build >/dev/null 2>&1 ||
  fail "reqgate: spin build refused a Kernel.require in a dead RUBY_ENGINE branch"
expect "reqgate: the dead Kernel.require's branch never runs" "spinel" "$("$SPIN" run 2>&1 | tail -1)"

# --- a git dependency's pin follows its manifest: moving `ref` from one tag to
# the next, or the dependency to another URL, is resolved again on `spin lock`,
# where the lock used to keep the old tag's commit until it was deleted. An
# unchanged ref keeps its pin when the tag it named has since moved. ---------
cd "$WORK"
mkdir refgem
cd refgem
git init -q
printf '[package]\nname = "refgem"\nversion = "1.0.0"\n' > spin.toml
printf 'module Refgem\n  def self.which = "one"\nend\n' > refgem.rb
git add spin.toml refgem.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm one
git -c tag.gpgsign=false tag v1
printf '[package]\nname = "refgem"\nversion = "2.0.0"\n' > spin.toml
printf 'module Refgem\n  def self.which = "two"\nend\n' > refgem.rb
git -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qam two
git -c tag.gpgsign=false tag v2
REF_V1=$(git rev-parse v1)
REF_V2=$(git rev-parse v2)
cd "$WORK"
"$SPIN" new refapp >/dev/null || fail "refapp: new refapp"
cd refapp
printf 'require "refgem"\nputs Refgem.which\n' > bin/refapp.rb
printf '[dependencies]\nrefgem = { git = "file://%s/refgem", ref = "v1" }\n' "$WORK" > spin.toml
"$SPIN" lock >/dev/null 2>&1 || fail "refapp: lock at v1"
grep -q "^ref = \"$REF_V1\"$" spin.lock || fail "refapp: the lock does not pin v1"
grep -q '^requested = "v1"$' spin.lock || fail "refapp: the lock does not record the ref it answers"
printf '[dependencies]\nrefgem = { git = "file://%s/refgem", ref = "v2" }\n' "$WORK" > spin.toml
"$SPIN" lock >/dev/null 2>&1 || fail "refapp: lock at v2"
grep -q "^ref = \"$REF_V2\"$" spin.lock || fail "refapp: moving ref to v2 kept the v1 pin"
expect "refapp: the build takes the new ref" "two" "$("$SPIN" run 2>&1 | tail -1)"
# offline, a ref changed since the lock is refused, not resolved to the
# vendored copy of the old pin
"$SPIN" vendor >/dev/null 2>&1 || fail "refapp: vendor at v2"
printf '[dependencies]\nrefgem = { git = "file://%s/refgem", ref = "v1" }\n' "$WORK" > spin.toml
OUT=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) && fail "refapp: offline lock took a changed ref"
echo "$OUT" | grep -q "ref changed since spin.lock" || fail "refapp: offline refusal does not say why: $OUT"
grep -q "^ref = \"$REF_V2\"$" spin.lock || fail "refapp: the refused offline lock rewrote spin.lock"
printf '[dependencies]\nrefgem = { git = "file://%s/refgem", ref = "v2" }\n' "$WORK" > spin.toml
# the same ref with the tag moved behind it: the pin stays
( cd "$WORK/refgem" && git -c tag.gpgsign=false tag -f v2 "$REF_V1" >/dev/null 2>&1 )
"$SPIN" lock >/dev/null 2>&1 || fail "refapp: relock at a moved v2"
grep -q "^ref = \"$REF_V2\"$" spin.lock || fail "refapp: an unchanged ref lost its pin"

# --- a test edit is no input of an executable: touching test/*.rb leaves
# `spin build` up to date, where a bin/*.rb edit rebuilds. A private copy of
# the toolchain, its files dated 2000 (as the runtime freshness case has):
# the live one's archives move under a gate that builds beside this script,
# and a build is stale by them.
cd "$WORK"
TE_BIN="$WORK/te-toolchain"
[ "$layout" = installed ] || TE_BIN="$TE_BIN/bin"
mkdir -p "$TE_BIN"
cp "$SPIN" "$TE_BIN/spin"
cp "$COMPILER" "$TE_BIN/spinel"
cp -R "$TOOLCHAIN/lib" "$WORK/te-toolchain/lib"
cp -R "$TOOLCHAIN/builtins" "$WORK/te-toolchain/builtins"
find "$WORK/te-toolchain" -type f -exec touch -t 200001010000 {} +
"$TE_BIN/spin" new testedit >/dev/null || fail "testedit: new testedit"
cd testedit
mkdir -p test
printf 'puts "ok"\n' > test/testedit_test.rb
# (the freshness compares whole seconds: the first build in the second the
# sources were written is stale by its own inputs)
sleep 1.1
"$TE_BIN/spin" build >/dev/null 2>&1 || fail "testedit: first build"
sleep 1.1; touch test/testedit_test.rb
OUT=$("$TE_BIN/spin" build 2>&1 | tail -1)
case "$OUT" in *"(up to date)"*) ;; *) fail "testedit: a test edit rebuilt the executable: $OUT" ;; esac
sleep 1.1; touch bin/testedit.rb; sleep 1.1
OUT=$("$TE_BIN/spin" build 2>&1 | tail -1)
case "$OUT" in *"(up to date)"*) fail "testedit: a bin edit did not rebuild" ;; esac
# (a source the program does not load, as one the executable itself writes, is
# no input of it; one it does load is, new or old)
mkdir -p gen && printf 'puts "generated"\n' > gen/out.rb
OUT=$("$TE_BIN/spin" build 2>&1 | tail -1)
case "$OUT" in *"(up to date)"*) ;; *) fail "testedit: a file nothing loads rebuilt the executable: $OUT" ;; esac
printf 'puts "part"\n' > gen/part.rb
printf 'require_relative "../gen/part"\n' > bin/testedit.rb
sleep 1.1; "$TE_BIN/spin" build >/dev/null 2>&1 || fail "testedit: build with a part"
sleep 1.1; touch gen/part.rb
OUT=$("$TE_BIN/spin" build 2>&1) || fail "testedit: the build after an edit of a loaded file failed: $OUT"
case "$OUT" in *"(up to date)"*) fail "testedit: an edit of a loaded file did not rebuild" ;; "build testedit"*) ;; *) fail "testedit: an edit of a loaded file: $OUT" ;; esac
sleep 1.1; touch spin.toml
OUT=$("$TE_BIN/spin" build 2>&1) || fail "testedit: the build after a manifest edit failed: $OUT"
case "$OUT" in *"(up to date)"*) fail "testedit: a manifest edit did not rebuild" ;; "build testedit"*) ;; *) fail "testedit: a manifest edit: $OUT" ;; esac
# (a require that names another file now, though an older one, is a new input;
# so is one that names none)
mkdir -p part
printf 'puts "old"\n' > part/part.rb; touch -t 200001010000 part/part.rb
printf 'puts "new"\n' > part.rb
printf 'require "part"\n' > bin/testedit.rb
sleep 1.1; [ "$("$TE_BIN/spin" run 2>/dev/null | tail -1)" = new ] || fail "testedit: part.rb was not loaded"
sleep 1.1; mv part.rb part.moved
OUT=$("$TE_BIN/spin" run 2>/dev/null | tail -1)
[ "$OUT" = old ] || fail "testedit: the code of a file no longer there still ran: $OUT"
sleep 1.1; mv part/part.rb part.old
OUT=$("$TE_BIN/spin" build 2>&1) && fail "testedit: a build whose required file is gone passed: $OUT"
# (a loaded file in a directory the scan leaves out is an input all the same)
printf 'puts "helper"\n' > test/helper.rb
printf 'require_relative "../test/helper"\n' > bin/testedit.rb
sleep 1.1; [ "$("$TE_BIN/spin" run 2>/dev/null | tail -1)" = helper ] || fail "testedit: test/helper.rb was not loaded"
printf 'puts "edited"\n' > test/helper.rb
sleep 1.1; OUT=$("$TE_BIN/spin" run 2>/dev/null | tail -1)
[ "$OUT" = edited ] || fail "testedit: an edit of a loaded file under test/ did not rebuild: $OUT"
mv test/helper.rb test/helper.old
OUT=$("$TE_BIN/spin" build 2>&1) && fail "testedit: a build whose required file under test/ is gone passed: $OUT"
# (so is a .rbs there, which seeds the build with the rest)
printf 'puts "sigs"\n' > bin/testedit.rb
printf 'class Sig\n  def a: (Integer) -> Integer\nend\n' > test/sig.rbs
sleep 1.1; "$TE_BIN/spin" build >/dev/null 2>&1 || fail "testedit: build with a .rbs under test/"
OUT=$("$TE_BIN/spin" build 2>&1 | tail -1)
case "$OUT" in *"(up to date)"*) ;; *) fail "testedit: a .rbs under test/ left alone rebuilt the executable: $OUT" ;; esac
# A tool checkout in build/ can carry deliberately broken test signatures.
# Adding one must leave the binary fresh and the next real build must ignore it.
mkdir -p build/tool/test
printf 'class (\n' > build/tool/test/broken.rbs
OUT=$("$TE_BIN/spin" build 2>&1) || fail "testedit: a .rbs under build/ broke the build: $OUT"
case "$OUT" in *"(up to date)"*) ;; *) fail "testedit: a .rbs under build/ rebuilt the executable: $OUT" ;; esac
sleep 1.1; touch test/sig.rbs
OUT=$("$TE_BIN/spin" build 2>&1) || fail "testedit: the build after an edit of a .rbs under test/ failed: $OUT"
case "$OUT" in *"(up to date)"*) fail "testedit: an edit of a .rbs under test/ did not rebuild" ;; "build testedit"*) ;; *) fail "testedit: the build after an edit of a .rbs under test/: $OUT" ;; esac
mv test/sig.rbs test/sig.old
OUT=$("$TE_BIN/spin" build 2>&1) || fail "testedit: the build after the removal of a .rbs under test/ failed: $OUT"
case "$OUT" in *"(up to date)"*) fail "testedit: a .rbs gone from test/ did not rebuild" ;; "build testedit"*) ;; *) fail "testedit: the build after the removal of a .rbs under test/: $OUT" ;; esac
# (a binary built with flags of its own is not the plain build's)
printf 'puts "plain"\n' > bin/testedit.rb
sleep 1.1; "$TE_BIN/spin" build -- --no-line-map >/dev/null 2>&1 || fail "testedit: build with a flag"
OUT=$("$TE_BIN/spin" build 2>&1) || fail "testedit: the build after one with a flag failed: $OUT"
case "$OUT" in *"(up to date)"*) fail "testedit: a plain build reused a binary built with a flag" ;; "build testedit"*) ;; *) fail "testedit: the build after one with a flag: $OUT" ;; esac
OUT=$("$TE_BIN/spin" build 2>&1 | tail -1)
case "$OUT" in *"(up to date)"*) ;; *) fail "testedit: the plain build after it was not reused: $OUT" ;; esac
# (carried C compiled again for other flags is linked again, though its object
# keeps its path and no source changed)
cat > "$WORK/te-pkg-config" <<EOF
#!/bin/sh
[ "\$1 \$2" = "--cflags tefactor" ] && { cat "$WORK/te-factor"; exit 0; }
exit 1
EOF
mkdir -p "$WORK/te-path" src && mv "$WORK/te-pkg-config" "$WORK/te-path/pkg-config"
chmod +x "$WORK/te-path/pkg-config"
printf 'int te_factor(void) { return FACTOR; }\n' > src/te.c
printf '[package]\nname = "testedit"\nversion = "0.1.0"\nsources = ["src/*.c"]\n\n[native]\npkg_config = ["tefactor"]\n' > spin.toml
printf 'module TE\n  ffi_func :te_factor, [], :int\nend\nputs TE.te_factor\n' > bin/testedit.rb
echo "-DFACTOR=4" > "$WORK/te-factor"
sleep 1.1; OUT=$(PATH="$WORK/te-path:$PATH" "$TE_BIN/spin" run 2>&1 | tail -1)
[ "$OUT" = 4 ] || fail "testedit: carried C with flags of pkg-config: $OUT"
echo "-DFACTOR=5" > "$WORK/te-factor"
sleep 1.1; touch gen/out.rb
OUT=$(PATH="$WORK/te-path:$PATH" "$TE_BIN/spin" run 2>&1 | tail -1)
[ "$OUT" = 5 ] || fail "testedit: carried C compiled again was not linked again: $OUT"
sleep 1.1; touch gen/out.rb
OUT=$(PATH="$WORK/te-path:$PATH" "$TE_BIN/spin" build 2>&1 | tail -1)
case "$OUT" in *"(up to date)"*) ;; *) fail "testedit: carried C left alone rebuilt the executable: $OUT" ;; esac

# --- a locked commit is fetched alone, whichever object format it has ----------
# `git fetch --depth 1` of a pinned commit needs a repository in the commit's
# object format. spin falls back to a full clone, which gives the same lockfile
# and package, so the git commands spin runs are what is checked.
mkdir -p "$WORK/of/bin"
cat > "$WORK/of/bin/git" <<EOF
#!/bin/sh
echo "\$*" >> "$WORK/of/git.log"
case "\$SPIN_E2E_OLD_GIT \$*" in "1 "*--object-format*) exit 129 ;; esac
exec "$(command -v git)" "\$@"
EOF
chmod +x "$WORK/of/bin/git"
shallow_case() { # shallow_case <package format> <default format> [old-git]
  c="$WORK/of/$1-$2$3"
  url="file://$c/pkg"
  mkdir -p "$c/pkg" "$c/app"
  (
    export GIT_DEFAULT_HASH="$1"
    cd "$c/pkg"
    git init -q
    printf '[package]\nname = "dep"\n' > spin.toml
    git add spin.toml
    git -c user.email=spin@e2e -c user.name=spin-e2e commit -qm init
  )
  printf '[package]\nname = "app"\n\n[dependencies]\ndep = { git = "%s" }\n' "$url" > "$c/app/spin.toml"
  (
    export GIT_DEFAULT_HASH="$2" PATH="$WORK/of/bin:$PATH" SPIN_E2E_OLD_GIT="${3:+1}"
    cd "$c/app"
    XDG_CACHE_HOME="$c/lock-cache" "$SPIN" lock >/dev/null 2>&1 || fail "object format $1/$2$3: lock"
    : > "$WORK/of/git.log"
    XDG_CACHE_HOME="$c/fetch-cache" "$SPIN" fetch >/dev/null 2>&1 || fail "object format $1/$2$3: fetch"
  )
  grep -q "fetch -q --depth 1 -- $url " "$WORK/of/git.log" || fail "object format $1/$2$3: no shallow fetch"
  if grep -q "clone.* $url " "$WORK/of/git.log"; then fail "object format $1/$2$3: cloned the package"; fi
}
shallow_case sha1 sha1
# a git before 2.29 has no --object-format
shallow_case sha1 sha1 -old
if git init -q --object-format=sha256 "$WORK/of/probe" 2>/dev/null; then
  shallow_case sha256 sha1
  shallow_case sha1 sha256
  shallow_case sha256 sha256
fi

# --- index: the constraints of the whole graph choose one release ----------------
# The first manifest to name a package chose its release, and the constraints
# read after it were dropped: with `one` before `two` the build took a base
# outside two's "~> 1.2".
MVS="$WORK/mvs"
mkdir -p "$MVS/index/packages"
release() { # release <name> <version> [dependency line]..
  r_name="$1"; r_ver="$2"; shift 2
  mkdir -p "$MVS/$r_name"
  ( cd "$MVS/$r_name"
    [ -d .git ] || git init -q
    { printf '[package]\nname = "%s"\nversion = "%s"\n\n[dependencies]\n' "$r_name" "$r_ver"
      for d in "$@"; do printf '%s\n' "$d"; done; } > spin.toml
    printf 'module M_%s\n  VERSION = "%s"\nend\n' "$r_name" "$r_ver" > "$r_name.rb"
    git add spin.toml "$r_name.rb"
    git -c commit.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm "$r_ver"
    f="$MVS/index/packages/$r_name.toml"
    [ -f "$f" ] || printf 'name = "%s"\nrepo = "file://%s/%s"\n' "$r_name" "$MVS" "$r_name" > "$f"
    printf '\n[[release]]\nversion = "%s"\nref = "%s"\n' "$r_ver" "$(git rev-parse HEAD)" >> "$f" )
}
release base 1.0.0
release base 1.1.0
release base 1.2.0
release one 1.0.0 'base = "~> 1.0"'
release two 1.0.0 'base = "~> 1.2"'
release high 1.0.0 'base = ">= 2.0"'
release pick 1.0.0 'base = ">= 1.2"'
release pick 1.1.0 'base = "*"'
release wants 1.0.0 'pick = ">= 1.1"'
release loopa 1.0.0 'loopb = ">= 2.0"'
release loopa 2.0.0
release loopb 1.0.0
release loopb 2.0.0 'loopa = ">= 2.0"'
mkdir -p "$MVS/local"
printf '[package]\nname = "base"\nversion = "9.0.0"\n' > "$MVS/local/spin.toml"
release near 1.0.0 "base = { path = \"$MVS/local\" }"
printf '\n[[probe]]\nversion = "1.0.0"\nspinel = "other"\nresult = "fail"\n' >> "$MVS/index/packages/base.toml"
( cd "$MVS/index" && git init -q && git add packages &&
  git -c commit.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm seed )
export SPIN_INDEX="file://$MVS/index"
mkdir -p "$MVS/app"
cd "$MVS/app"
app() { # app <dependency line>..
  { printf '[package]\nname = "app"\n\n[dependencies]\n'
    for d in "$@"; do printf '%s\n' "$d"; done; } > spin.toml
}
base_locked() { sed -n '/^\[lock\.base\]$/{n;p;}' spin.lock; }

for order in 'one two' 'two one'; do
  set -- $order
  rm -f spin.lock
  app "$1 = \"~> 1.0\"" "$2 = \"~> 1.0\""
  "$SPIN" lock >/dev/null || fail "constraints ($order): lock"
  expect "constraints ($order)" 'version = "1.2.0"' "$(base_locked)"
  expect "constraints ($order) tree" 2 "$("$SPIN" tree | grep -c 'base 1.2.0')"
done

# a probe warning is for a chosen release: base 1.0.0, which an early round takes
# for "*", is dropped for two's "~> 1.2"
rm -f spin.lock
app 'base = "*"' 'two = "*"'
out=$("$SPIN" lock 2>&1) || fail "probe of a dropped release: lock"
case "$out" in *"newest probe is a fail"*) fail "probe warning for a release not chosen: $out" ;; esac
rm -f spin.lock
app 'base = "*"'
out=$("$SPIN" lock 2>&1) || fail "probe of a chosen release: lock"
case "$out" in *"base 1.0.0's newest probe is a fail"*) ;; *) fail "no probe warning for the chosen release: $out" ;; esac

# no release satisfies them: the message names each constraint and its package
rm -f spin.lock
app 'one = "*"' 'high = "*"'
if out=$("$SPIN" lock 2>&1); then fail "unsatisfiable constraints were locked"; fi
expect "unsatisfiable constraints" "spin: no release of base satisfies >= 2.0 (from high 1.0.0), ~> 1.0 (from one 1.0.0)" "$out"

# pick 1.0.0 is dropped for 1.1.0, and its ">= 1.2" with it
app 'pick = "*"' 'base = "~> 1.0"' 'wants = "*"'
"$SPIN" lock >/dev/null || fail "dropped release: lock"
expect "dropped release leaves no constraint" 'version = "1.0.0"' "$(base_locked)"

# a pin that satisfies each constraint stays, and the lock stays as it is
rm -f spin.lock
app 'base = "1.1.0"'
"$SPIN" lock >/dev/null
app 'base = "*"' 'one = "*"'
"$SPIN" lock >/dev/null
expect "valid pin stays" 'version = "1.1.0"' "$(base_locked)"
cp spin.lock spin.lock.was
"$SPIN" lock >/dev/null
cmp -s spin.lock spin.lock.was || fail "a valid lock changed"
SPIN_OFFLINE=1 "$SPIN" lock >/dev/null || fail "a valid lock does not resolve offline"
cmp -s spin.lock spin.lock.was || fail "a valid lock changed offline"
# the pin satisfies the app's "*" and not two's "~> 1.2"
app 'base = "*"' 'one = "*"' 'two = "*"'
out=$("$SPIN" lock 2>&1) || fail "pin outside the second constraint: lock"
case "$out" in *"spin.lock pins base 1.1.0 outside *, ~> 1.0, ~> 1.2; reselecting 1.2.0"*) ;; *) fail "pin outside the second constraint: $out" ;; esac
expect "pin checked against each constraint" 'version = "1.2.0"' "$(base_locked)"

# two packages name two sources; the app's own spin.toml settles it
rm -f spin.lock
app 'one = "*"' 'near = "*"'
if out=$("$SPIN" lock 2>&1); then fail "two sources were locked"; fi
case "$out" in *"dependency base has two sources: "*"(from near 1.0.0)"*) ;; *) fail "two sources: $out" ;; esac
app 'one = "*"' 'near = "*"' 'base = "~> 1.1"'
"$SPIN" lock >/dev/null || fail "the app's index source: lock"
expect "the app's index source wins" 'version = "1.1.0"' "$(base_locked)"
app 'one = "*"' "base = { path = \"$MVS/local\" }"
"$SPIN" lock >/dev/null || fail "the app's path source: lock"
expect "the app's path source wins" 'version = "9.0.0"' "$(base_locked)"

# a release that an early round takes and cannot fetch does not stop the run:
# base 1.2.0, asked for by pick 1.0.0, which wants' ">= 1.1" drops
rm -rf "$XDG_CACHE_HOME/spin/packages" spin.lock
cp "$MVS/index/packages/base.toml" "$MVS/base.toml.was"
sed 's/^ref = "'"$(git -C "$MVS/base" rev-parse HEAD)"'"$/ref = "0000000000000000000000000000000000000000"/' "$MVS/base.toml.was" > "$MVS/index/packages/base.toml"
index_commit() { git -C "$MVS/index" -c commit.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qam "$1"; rm -rf "$XDG_CACHE_HOME"/spin/index*; }
index_commit "base 1.2.0 cannot be fetched"
app 'pick = "*"' 'base = "~> 1.0"' 'wants = "*"'
"$SPIN" lock >/dev/null 2>&1 || fail "unfetchable release that is not chosen: lock"
expect "unfetchable release that is not chosen" 'version = "1.0.0"' "$(base_locked)"
# chosen in the end, it is the error
app 'base = "~> 1.2"'
if out=$("$SPIN" lock 2>&1); then fail "an unfetchable release was locked"; fi
case "$out" in *"fetch failed: base has no commit 0000000000"*) ;; *) fail "unfetchable release: $out" ;; esac
cp "$MVS/base.toml.was" "$MVS/index/packages/base.toml"
index_commit "restore base"

# a git dependency that an early round takes and cannot clone leaves no git
# text behind: gone 1.0.0 names it, and mid's ">= 1.1", two packages down, drops
# that release after the clone was tried
release gone 1.0.0 "lost = { git = \"file://$MVS/no-such-repo\" }"
release gone 1.1.0
release mid 1.0.0 'gone = ">= 1.1"'
release needs 1.0.0 'mid = "*"'
git -C "$MVS/index" add packages
index_commit "gone, mid and needs"
rm -rf "$XDG_CACHE_HOME/spin/packages" spin.lock
app 'gone = "*"' 'needs = "*"'
"$SPIN" lock >out.txt 2>err.txt || fail "dropped git dependency: lock: $(cat err.txt)"
expect "dropped git dependency leaves stderr empty" "" "$(cat err.txt)"
# chosen in the end, git's text comes with the error
app 'gone = "1.0.0"'
if out=$("$SPIN" lock 2>&1); then fail "a missing git dependency was locked"; fi
case "$out" in *"fatal: "*"spin: fetch failed: git clone file://$MVS/no-such-repo"*) ;; *) fail "missing git dependency: $out" ;; esac

rm -rf "$XDG_CACHE_HOME/spin/packages" spin.lock vendor
app 'base = "~> 1.0"'
"$SPIN" lock >/dev/null 2>&1 || fail "stale vendor: lock"
"$SPIN" vendor >/dev/null 2>&1 || fail "stale vendor: vendor"
rm -rf "$XDG_CACHE_HOME/spin/packages"
cp spin.lock spin.lock.was
SPIN_OFFLINE=1 "$SPIN" lock >/dev/null 2>&1 || fail "vendored copy of the pin: offline lock"
app 'base = "~> 1.2"'
if out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1); then fail "a stale vendored copy was locked"; fi
case "$out" in *"--offline: base not in cache or vendor"*) ;; *) fail "stale vendored copy: $out" ;; esac
cmp -s spin.lock spin.lock.was || fail "stale vendored copy: the lock changed"
# a stamped copy wins over an unstamped one that is listed after it
app 'base = "~> 1.0"'
cp -R vendor/packages/base-1.0.0 vendor/packages/base-4.0.0
rm vendor/packages/base-4.0.0/.spin-sha
out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) || fail "stamped and unstamped copies: offline lock"
case "$out" in *unchecked*) fail "an unstamped copy won over the stamped one: $out" ;; esac
rm -rf vendor/packages/base-4.0.0
# a copy with no .spin-sha is used, and said to be unchecked
rm vendor/packages/base-1.0.0/.spin-sha
app 'base = "~> 1.0"'
out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) || fail "unstamped vendored copy: offline lock"
case "$out" in *"vendor/packages/base-1.0.0 has no .spin-sha; using it unchecked"*) ;; *) fail "unstamped vendored copy: $out" ;; esac
rm -rf vendor spin.lock.was

# a build reads the vendored copy when its stamp is the locked commit or is
# missing, and the resolved copy when the stamp names another commit
rm -rf spin.lock vendor build
app 'base = "~> 1.0"'
mkdir -p bin
printf 'require "base"\nputs M_base::VERSION\n' > bin/app.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "vendored build: vendor"
"$SPIN" lock >/dev/null 2>&1 || fail "vendored build: lock"
copy=vendor/packages/base-1.0.0
printf 'module M_base\n  VERSION = "vendored"\nend\n' > $copy/base.rb
expect "a copy of the locked commit is built" vendored "$("$SPIN" run 2>/dev/null | tail -1)"
rm $copy/.spin-sha; "$SPIN" clean >/dev/null
out=$("$SPIN" run 2>&1) || fail "unstamped copy: run"
expect "an unstamped copy is built" vendored "$(echo "$out" | tail -1)"
case "$out" in *"vendor/packages/base-1.0.0 has no .spin-sha; using it unchecked"*) ;; *) fail "unstamped copy built without a warning: $out" ;; esac
git -C "$MVS/base" rev-parse HEAD > $copy/.spin-sha; "$SPIN" clean >/dev/null
expect "a copy of another commit is not built" 1.0.0 "$("$SPIN" run 2>/dev/null | tail -1)"
rm -rf vendor build bin/app.rb

# what a manifest or the index names reaches git as one word, never as shell
# syntax or as an option
for spec in "git = \"file://$MVS/\$(touch $MVS/ran)\"" \
            "git = \"file://$MVS/base\", ref = \"\$(touch $MVS/ran)\""; do
  rm -f spin.lock
  app "base = { $spec }"
  if "$SPIN" lock >/dev/null 2>&1; then fail "a git source of shell syntax was locked: $spec"; fi
  [ ! -e "$MVS/ran" ] || fail "a manifest's git value ran as a command: $spec"
done
rm -f spin.lock
app "base = { git = \"--upload-pack=touch $MVS/ran\" }"
if out=$("$SPIN" lock 2>&1); then fail "a git URL that is an option was locked"; fi
case "$out" in *'cannot begin with "-"'*) ;; *) fail "option as a git URL: $out" ;; esac
# the blanks at the ends of a URL or a ref and a leading "~/" mean what they
# meant to the shell, and spin.lock keeps what the manifest writes
mkdir -p "$MVS/home"
cp -R "$MVS/base" "$MVS/home/tl"
git -C "$MVS/home/tl" branch -f side
for spec in 'git = "~/tl"' "git = \"  file://$MVS/base  \"" 'git = "~/tl", ref = " side "'; do
  rm -rf spin.lock "$XDG_CACHE_HOME/spin/packages"
  app "base = { $spec }"
  out=$(HOME="$MVS/home" "$SPIN" lock 2>&1) || fail "a git source written $spec: $out"
  url=$(printf '%s' "$spec" | sed 's/^git = "\([^"]*\)".*/\1/')
  grep -q "^git = \"$url\"$" spin.lock || fail "spin.lock rewrote the URL of $spec"
  cp spin.lock spin.lock.was
  HOME="$MVS/home" "$SPIN" lock >/dev/null 2>&1 || fail "relock of $spec"
  cmp -s spin.lock spin.lock.was || fail "the lock of $spec changed"
done
rm -rf spin.lock spin.lock.was "$XDG_CACHE_HOME/spin/packages" "$XDG_CACHE_HOME"/spin/index*
cp -R "$MVS/index" "$MVS/home/idx"
app 'base = "~> 1.0"'
HOME="$MVS/home" SPIN_INDEX='~/idx' "$SPIN" lock >/dev/null 2>&1 || fail "SPIN_INDEX under ~/: lock"
HOME="$MVS/home" SPIN_INDEX='~/idx' SPIN_OFFLINE=1 "$SPIN" lock >/dev/null 2>&1 || fail "SPIN_INDEX under ~/: the clone is not found again"
rm -rf spin.lock "$XDG_CACHE_HOME"/spin/index*

# offline with no spin.lock, a vendored git copy names its commit by its stamp,
# and a copy without one builds but cannot be locked
printf 'require "base"\nputs M_base::VERSION\n' > bin/app.rb
for ref in '' ', ref = "side"'; do
  rm -rf spin.lock vendor build "$XDG_CACHE_HOME/spin/packages"
  app "base = { git = \"file://$MVS/home/tl\"$ref }"
  "$SPIN" vendor >/dev/null 2>&1 || fail "offline git, no lock$ref: vendor"
  rm -rf "$XDG_CACHE_HOME/spin/packages"
  out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) || fail "offline git, no lock$ref: $out"
  grep -q "^ref = \"$(git -C "$MVS/home/tl" rev-parse HEAD)\"\$" spin.lock || fail "offline git, no lock$ref: the commit is not locked"
  rm spin.lock vendor/packages/base-1.2.0/.spin-sha
  expect "offline git, unstamped copy$ref: run" 1.2.0 "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
  if out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1); then fail "a copy with no commit was locked$ref"; fi
  case "$out" in *"cannot lock base: its vendored copy has no .spin-sha"*"run spin lock online"*) ;; *) fail "offline git, unstamped copy$ref: $out" ;; esac
  [ ! -e spin.lock ] || fail "offline git, unstamped copy$ref: wrote spin.lock"
done
rm -rf vendor build bin/app.rb

# two packages may spell one git source differently: the lock holds in either
# order of the two, and the first one met is the one fetched and written
for d in one two; do
  mkdir -p "$MVS/$d"
  : > "$MVS/$d/$d.rb"
done
names() { printf '[package]\nname = "%s"\n\n[dependencies]\nbase = { git = "%s" }\n' "$1" "$2" > "$MVS/$1/spin.toml"; }
for pair in "~/tl $MVS/home/tl" "$MVS/home/tl ~/tl" "file://$MVS/home/tl $MVS/home/tl/"; do
  rm -rf spin.lock
  names one "${pair% *}"
  names two "${pair#* }"
  app 'one = { path = "../one" }' 'two = { path = "../two" }'
  out=$(HOME="$MVS/home" "$SPIN" lock 2>&1) || fail "one git source written $pair: $out"
  grep -q "^git = \"${pair% *}\"$" spin.lock || fail "one git source written $pair: not the first met"
  cp spin.lock spin.lock.was
  app 'two = { path = "../two" }' 'one = { path = "../one" }'
  out=$(HOME="$MVS/home" "$SPIN" lock 2>&1) || fail "one git source written $pair, other order: $out"
  grep '^git\|^ref\|^requested' spin.lock > got; grep '^git\|^ref\|^requested' spin.lock.was > was
  cmp -s got was || fail "the lock of $pair changed with the order of the packages"
done
# a remote address names one repository with and without ".git"
for pair in "https://h.invalid/a/b https://h.invalid/a/b.git" "git@h.invalid:a/b.git git@h.invalid:a/b" "git@h.invalid:a/b https://h.invalid/a/b"; do
  rm -rf spin.lock
  names one "${pair% *}"
  names two "${pair#* }"
  app 'one = { path = "../one" }' 'two = { path = "../two" }'
  out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) && fail "nothing to fetch $pair from"
  case "$pair" in
    "git@h.invalid:a/b https://"*) case "$out" in *"two sources: git ${pair#* }"*"git ${pair% *}"*|*"two sources: git ${pair% *}"*"git ${pair#* }"*) ;; *) fail "two addresses $pair: $out" ;; esac ;;
    *) case "$out" in *"--offline: base not in cache or vendor"*) ;; *) fail "one address written $pair: $out" ;; esac ;;
  esac
done
rm -f spin.lock spin.lock.was got was
# an index entry whose repository moves to a mirror keeps the locked version
rm -rf spin.lock "$XDG_CACHE_HOME"/spin/index*
app 'base = "~> 1.2"'
"$SPIN" lock >/dev/null 2>&1 || fail "moved repository: lock"
app 'base = "*"'
cp -R "$MVS/base" "$MVS/mirror"
cp "$MVS/index/packages/base.toml" "$MVS/base.toml.moved"
sed "s|^repo = .*|repo = \"file://$MVS/mirror\"|" "$MVS/base.toml.moved" > "$MVS/index/packages/base.toml"
index_commit "base moves to a mirror"
out=$("$SPIN" lock 2>&1) || fail "moved repository: $out"
case "$out" in *"resolving it again"*) fail "moved repository: the pin was dropped" ;; esac
grep -q '^version = "1.2.0"$' spin.lock || fail "moved repository: the version changed"
grep -q "^git = \"file://$MVS/mirror\"$" spin.lock || fail "moved repository: the new address is not written"
cp "$MVS/base.toml.moved" "$MVS/index/packages/base.toml"
index_commit "base moves back"
# a commit of a former git source that the index does not name does not survive
rm -rf spin.lock
git -C "$MVS/home/tl" -c commit.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm fork --allow-empty
app "base = { git = \"$MVS/home/tl\" }"
"$SPIN" lock >/dev/null 2>&1 || fail "move to the index: lock from git"
app 'base = "*"'
out=$("$SPIN" lock 2>&1) || fail "move to the index: $out"
case "$out" in *"pins base for another git source or ref"*) ;; *) fail "the pin of another repository was kept: $out" ;; esac
grep -q "^git = \"file://$MVS/base\"$" spin.lock || fail "move to the index: spin.lock"
# offline that commit is what there is: the lock keeps its address, and the
# next run online resolves it again
rm -rf spin.lock
app "base = { git = \"$MVS/home/tl\" }"
"$SPIN" lock >/dev/null 2>&1 || fail "offline move to the index: lock from git"
app 'base = "*"'
out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) || fail "offline move to the index: $out"
grep -q "^git = \"$MVS/home/tl\"$" spin.lock || fail "offline move to the index: the address of the pin is gone"
rm -rf "$XDG_CACHE_HOME/spin/packages"
out=$("$SPIN" lock 2>&1) || fail "online after an offline lock: $out"
case "$out" in *"pins base for another git source or ref"*) ;; *) fail "online after an offline lock kept the pin: $out" ;; esac
grep -q "^git = \"file://$MVS/base\"$" spin.lock || fail "online after an offline lock: spin.lock"
# the same when the index no longer lists the version the other address had
rm -rf spin.lock
app "base = { git = \"$MVS/home/tl\" }"
"$SPIN" lock >/dev/null 2>&1 || fail "unlisted version: lock from git"
sed 's/^version = "1.2.0"$/version = "0.0.1"/' spin.lock > spin.lock.new
grep -q '^version = "0.0.1"$' spin.lock.new || fail "unlisted version: setup"
mv spin.lock.new spin.lock
app 'base = "*"'
out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) || fail "unlisted version, offline: $out"
grep -q "^git = \"$MVS/home/tl\"$" spin.lock || fail "unlisted version: the address of the pin is gone"
rm -rf "$XDG_CACHE_HOME/spin/packages"
"$SPIN" lock >/dev/null 2>&1 || fail "unlisted version: online after offline"
grep -q "^git = \"file://$MVS/base\"$" spin.lock || fail "unlisted version: spin.lock"
grep -q "^ref = \"$(git -C "$MVS/home/tl" rev-parse HEAD)\"$" spin.lock && fail "unlisted version: the pin was kept"
# an index pin, then a git dependency with a ref: the ref is resolved
git -C "$MVS/base" tag -f v2 >/dev/null
git -C "$MVS/base" -c commit.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e commit -qm later --allow-empty
v2=$(git -C "$MVS/base" rev-parse v2)
grep -q "\"$v2\"" "$MVS/index/packages/base.toml" || fail "index pin to git ref: setup"
git -C "$MVS/base" tag -f v2 >/dev/null
v2=$(git -C "$MVS/base" rev-parse v2)
for url in "file://$MVS/base" "$MVS/base"; do
  rm -rf spin.lock
  app 'base = "*"'
  "$SPIN" lock >/dev/null 2>&1 || fail "index pin to git ref: lock"
  app "base = { git = \"$url\", ref = \"v2\" }"
  if [ "$url" = "file://$MVS/base" ]; then
    out=$(SPIN_OFFLINE=1 "$SPIN" lock 2>&1) || fail "index pin to git ref, offline: $out"
    grep -q '^requested' spin.lock && fail "an unchecked pin was recorded for the ref"
  fi
  out=$("$SPIN" lock 2>&1) || fail "index pin to git ref $url: $out"
  grep -q "^ref = \"$v2\"$" spin.lock || fail "index pin to git ref $url: the ref was not resolved"
  grep -q '^requested = "v2"$' spin.lock || fail "index pin to git ref $url: requested"
done
# a git lock without `requested` whose ref names the pin stays as it is
grep -v '^requested' spin.lock > spin.lock.new && mv spin.lock.new spin.lock
out=$("$SPIN" lock 2>&1) || fail "a lock without requested: $out"
case "$out" in *"resolving it again"*) fail "a lock without requested lost its pin" ;; esac
grep -q "^ref = \"$v2\"$" spin.lock || fail "a lock without requested: ref"
# without `requested`: a branch that advanced keeps the pin, a tag that names
# another commit does not
g() { git -C "$MVS/base" -c commit.gpgsign=false -c tag.gpgsign=false -c user.email=spin@e2e -c user.name=spin-e2e "$@"; }
unrequested() { # unrequested <ref>: lock it, then drop `requested`
  rm -rf spin.lock
  app "base = { git = \"file://$MVS/base\", ref = \"$1\" }"
  "$SPIN" lock >/dev/null 2>&1 || fail "lock of ref $1"
  grep -v '^requested' spin.lock > spin.lock.new && mv spin.lock.new spin.lock
  cp spin.lock spin.lock.was
}
g branch -f side2
unrequested side2
g branch -f side2 "$(g commit-tree -p side2 -m on 'side2^{tree}')"
out=$("$SPIN" lock 2>&1) || fail "advanced branch: $out"
case "$out" in *"resolving it again"*) fail "a branch that advanced dropped the pin" ;; esac
expect "advanced branch: ref" "$(grep '^ref' spin.lock.was)" "$(grep '^ref' spin.lock)"
g tag -f -a -m v3 v3 side2
# only a command that writes spin.lock asks what the ref is, and not for a sha
mkdir -p "$MVS/shim"
real=$(command -v git)
printf '#!/bin/sh\necho "$*" >> "%s/git.log"\nexec "%s" "$@"\n' "$MVS" "$real" > "$MVS/shim/git"
chmod +x "$MVS/shim/git"
asked() { grep -c 'ls-remote' "$MVS/git.log" || true; }
printf 'require "base"\nputs M_base::VERSION\n' > bin/app.rb
unrequested v3
: > "$MVS/git.log"
for i in 1 2; do PATH="$MVS/shim:$PATH" "$SPIN" build >/dev/null 2>&1 || fail "build on a lock without requested"; done
expect "builds on a lock without requested ask" 0 "$(asked)"
PATH="$MVS/shim:$PATH" "$SPIN" lock >/dev/null 2>&1 || fail "lock asks"
expect "lock asks once" 1 "$(asked)"
for sha in "$(g rev-parse 'v3^{}')" "$(g rev-parse --short 'v3^{}')"; do
  unrequested v3
app "base = { git = \"file://$MVS/base\", ref = \"$sha\" }"
  : > "$MVS/git.log"
  PATH="$MVS/shim:$PATH" "$SPIN" lock >/dev/null 2>&1 || fail "lock of a sha ref"
  expect "a sha ref is not asked about" 0 "$(asked)"
  grep -q "^requested = \"$sha\"$" spin.lock || fail "a sha ref that names the pin was not recorded"
done
rm -rf build bin/app.rb
unrequested v3
out=$("$SPIN" lock 2>&1) || fail "annotated tag: $out"
case "$out" in *"resolving it again"*) fail "an annotated tag that names the pin dropped it" ;; esac
unrequested v3
g tag -f -a -m v3 v3 "$(g commit-tree -p side2 -m on2 'side2^{tree}')"
out=$("$SPIN" lock 2>&1) || fail "moved tag: $out"
case "$out" in *"resolving it again"*) ;; *) fail "a tag that names another commit kept the pin: $out" ;; esac
grep -q "^ref = \"$(g rev-parse 'v3^{}')\"$" spin.lock || fail "moved tag: ref"
unrequested v3
app "base = { git = \"file://$MVS/base\", ref = \"$(g rev-parse HEAD)\" }"
out=$("$SPIN" lock 2>&1) || fail "another commit: $out"
expect "another commit: the pin is kept" "$(grep '^ref' spin.lock.was)" "$(grep '^ref' spin.lock)"
grep -q '^requested' spin.lock && fail "another commit was recorded beside the old pin"
# a repository that cannot be asked: the pin in the cache is kept, and a lock
# with `requested` does not ask at all
unrequested v3
mv "$MVS/base" "$MVS/base.gone"
out=$("$SPIN" lock 2>&1) || fail "repository gone, no requested: $out"
expect "repository gone: ref" "$(grep '^ref' spin.lock.was)" "$(grep '^ref' spin.lock)"
grep -q '^requested' spin.lock && fail "repository gone: an unchecked pin was recorded for the ref"
mv "$MVS/base.gone" "$MVS/base"
"$SPIN" lock >/dev/null 2>&1 || fail "repository back"
grep -q '^requested = "v3"$' spin.lock || fail "repository back: requested"
mv "$MVS/base" "$MVS/base.gone"
"$SPIN" lock >/dev/null 2>&1 || fail "repository gone, requested"
mv "$MVS/base.gone" "$MVS/base"
rm -rf spin.lock spin.lock.was
app 'base = "*"'
"$SPIN" lock >/dev/null 2>&1 || fail "index pin restored"
# the lock of an index entry stays as it is when the entry's repo is written another way
cp spin.lock spin.lock.was
for repo in "file://$MVS/base/" "$MVS/base" "file://$MVS/base "; do
  sed "s|^repo = .*|repo = \"$repo\"|" "$MVS/index/packages/base.toml" > "$MVS/toml" && cp "$MVS/toml" "$MVS/index/packages/base.toml"
  index_commit "repo spelled another way"
  out=$("$SPIN" lock 2>&1) || fail "index repo written $repo: $out"
  case "$out" in *"resolving it again"*) fail "index repo written $repo dropped the pin" ;; esac
  expect "index repo written $repo: ref" "$(grep '^ref' spin.lock.was)" "$(grep '^ref' spin.lock)"
done
sed "s|^repo = .*|repo = \"file://$MVS/base\"|" "$MVS/index/packages/base.toml" > "$MVS/toml" && cp "$MVS/toml" "$MVS/index/packages/base.toml"
index_commit "repo restored"
rm -rf spin.lock spin.lock.was "$XDG_CACHE_HOME"/spin/index*

printf 'name = "sh"\nrepo = "file://%s/base"\n\n[[release]]\nversion = "1.0.0"\nref = "$(touch %s/ran)"\n' "$MVS" "$MVS" > "$MVS/index/packages/sh.toml"
git -C "$MVS/index" add packages
index_commit "a ref of shell syntax"
app 'sh = "*"'
if "$SPIN" lock >/dev/null 2>&1; then fail "an index ref of shell syntax was locked"; fi
[ ! -e "$MVS/ran" ] || fail "an index ref ran as a command"

rm -f spin.lock
app 'loopa = "*"' 'loopb = "*"'
if out=$("$SPIN" lock 2>&1); then fail "a cycle of releases was locked"; fi
case "$out" in *"does not settle: the choice of loopa, loopb keeps changing"*) ;; *) fail "cycle of releases: $out" ;; esac
unset SPIN_INDEX
cd "$WORK"

# --- what a path or a manifest spells reaches the shell as one word -----------------
# Paths were written into commands as they were: a project under a directory with
# a space did not build, and `spin clean` there removed another directory.
export SPIN_NATIVE_WAS="$SPIN_ALLOW_NATIVE_BUILD"
export SPIN_ALLOW_NATIVE_BUILD=1
SP="$WORK/a place"
mkdir -p "$SP"
export XDG_CACHE_HOME="$SP/the cache"
# the directory that the unquoted `rm -rf a place/p/build` would have removed
mkdir -p "$WORK/a" && : > "$WORK/a/keep"
mkdir -p "$SP/dep/vendor/mx" "$SP/dep/out put"
printf '[package]\nname = "dep"\nsources = ["*.c"]\n\n[[build]]\nworkdir = "vendor/mx"\ncommand = "test ! -e gone.tmp && test ! -e gone.bak && cp a.txt made.txt"\nexclude = ["*.tmp *.bak"]\nartifacts = ["made.txt"]\n' > "$SP/dep/spin.toml"
printf 'module Dep\n  ffi_func :dep_twice, [:int], :int\nend\n' > "$SP/dep/dep.rb"
printf '#include <stdint.h>\nintptr_t dep_twice(intptr_t x) { return x * 2; }\n' > "$SP/dep/dep_ext.c"
: > "$SP/dep/vendor/mx/a.txt"; : > "$SP/dep/vendor/mx/gone.tmp"; : > "$SP/dep/vendor/mx/gone.bak"
cd "$SP"
"$SPIN" new p >/dev/null || fail "space: new"
cd p
printf '[package]\nname = "p"\n\n[dependencies]\ndep = { path = "../dep" }\n' > spin.toml
printf 'require "dep"\nputs Dep.dep_twice(21)\n' > bin/p.rb
mkdir -p test && printf 'require "dep"\nputs Dep.dep_twice(4)\n' > test/t.rb && printf '8\n' > test/t.rb.expected
out=$("$SPIN" run 2>&1) || fail "space: run: $out"
expect "space: run" 42 "$(echo "$out" | tail -1)"
"$SPIN" test >/dev/null 2>&1 || fail "space: test"
"$SPIN" test --regen >/dev/null 2>&1 || fail "space: test --regen"
printf 'puts ARGV\n' > bin/p.rb
expect "space: run arguments stay whole" 'two words;*' "$("$SPIN" run -- 'two words;*' 2>/dev/null | tail -1)"
"$SPIN" install --prefix "$SP/bin home" >/dev/null 2>&1 || fail "space: install"
[ -x "$SP/bin home/p" ] || fail "space: install left no binary"
HOME="$SP/a home" XDG_BIN_HOME='~/bin' "$SPIN" install >/dev/null 2>&1 || fail "XDG_BIN_HOME under ~/: install"
[ -x "$SP/a home/bin/p" ] || fail "XDG_BIN_HOME under ~/: install left no binary"
"$SPIN" pack --out "$SP/packed here" >/dev/null 2>&1 || fail "space: pack"
[ -f "$SP/packed here/Makefile" ] || fail "space: pack wrote no Makefile"
"$SPIN" vendor >/dev/null 2>&1 || fail "space: vendor"
[ -f vendor/packages/dep-0.0.0/dep.rb ] || fail "space: vendor left no copy"
"$SPIN" clean >/dev/null || fail "space: clean"
[ ! -e build ] || fail "space: clean left build/"
[ -f "$WORK/a/keep" ] || fail "space: clean removed a directory outside the project"

# An exclude removes what it matches inside the scratch copy of the workdir and
# nothing else, however it is spelled; a link is removed and its target stays.
X="$SP/x"
mkdir -p "$X/out" "$X/h/w" "$X/app/bin"
: > "$X/out/keep"; : > "$X/abs"
printf 'puts 1\n' > "$X/app/bin/app.rb"
printf '[dependencies]\nh = { path = "../h" }\n' > "$X/app/spin.toml"
: > "$X/h/h.rb"; : > "$X/h/w/a"; ln -s "$X/out" "$X/h/w/ln"
excl() { # excl <pattern> <command of the build step>
  printf '[package]\nname = "h"\n\n[[build]]\nworkdir = "w"\nexclude = ["%s"]\ncommand = "%s && cp a b"\nartifacts = ["b"]\n' "$1" "$2" > "$X/h/spin.toml"
  rm -rf "$X/app/build"
  (cd "$X/app" && "$SPIN" build 2>&1)
}
: > "$XDG_CACHE_HOME/keep"; mkdir -p "$XDG_CACHE_HOME/spin/native"; : > "$XDG_CACHE_HOME/spin/native/keep"
for bad in "nothing $X/abs" 'ln/*' "$X/abs"; do
  if out=$(excl "$bad" true); then fail "exclude $bad left the workdir"; fi
  case "$out" in *"may not leave the workdir"*) ;; *) fail "exclude $bad: $out" ;; esac
done
if out=$(excl '*/keep' true); then fail "an exclude through a link left the workdir"; fi
case "$out" in *"*/keep (ln is a link that leads out)"*) ;; *) fail "the link is not named: $out" ;; esac
for quiet in 'nothing .?/keep' '.*/keep' '.?/.?/keep' 'a{b' '{.' 'x}{y'; do
  out=$(excl "$quiet" true) || fail "exclude $quiet: $out"
done
[ -f "$X/abs" ] && [ -f "$X/out/keep" ] && [ -f "$XDG_CACHE_HOME/spin/native/keep" ] || fail "an exclude removed a file outside the workdir"
out=$(excl ln 'test ! -e ln') || fail "exclude of a link: $out"
mkdir -p "$X/h/w/plain"
for slash in 'ln/' '*/'; do
  out=$(excl "$slash" 'test -L ln && test -e ln/keep') || fail "exclude $slash: a link is left: $out"
done
out=$(excl '*/' 'test ! -e plain && test -L ln') || fail "exclude */ of a directory: $out"
out=$(cd "$X/app" && rm -rf build "$XDG_CACHE_HOME/spin/native" && mkdir -p tmp && TMPDIR=tmp "$SPIN" build 2>&1) || fail "a relative TMPDIR: $out"
rm -rf "$X/app/tmp"
mkdir -p "$X/h/w/long"; pad=$(printf '%0200d' 0)
for i in $(seq 1 250); do : > "$X/h/w/long/$pad-$i"; done
out=$(excl 'long/*' 'rmdir long') || fail "exclude of long paths: $out"
rm -rf "$X/h/w/long"
mkdir -p "$X/h/w/ro" "$X/out/ro"; : > "$X/h/w/ro/x.o"; : > "$X/h/w/ro/keep"; chmod a-w "$X/h/w/ro" "$X/h/w/ro/keep" "$X/out/ro"; ln -s "$X/out/ro" "$X/h/w/rolink"
out=$(excl 'ro/x.o' 'test ! -e ro/x.o && ! find ro/keep -perm -200 | grep -q . && test -L rolink') || fail "exclude in a read-only directory: $out"
[ -z "$(find "$X/out/ro" -prune -perm -200)" ] || fail "the writable bit was set through a link"
cmd="mkdir z && : > z/f && chmod a-w z && test -e '$X/ok'"
if out=$(excl nothing "$cmd"); then fail "a failing build succeeded"; fi
: > "$X/ok"
out=$(excl nothing "$cmd") || fail "a read-only leftover of a failed build: $out"
chmod u+w "$X/h/w/ro" "$X/h/w/ro/keep" "$X/out/ro"; rm -rf "$X/h/w/ro" "$X/h/w/rolink" "$X/out/ro" "$X/ok"
keys() { ls -d "$XDG_CACHE_HOME"/spin/native/h-*-build-* | wc -l | tr -d ' '; }
: > "$X/h/w/one"; : > "$X/h/w/two"; ln -s one "$X/h/w/pick"; ln -s nowhere "$X/h/w/dangling"
rm -rf "$XDG_CACHE_HOME/spin/native"
out=$(excl nothing true) || fail "a dangling link in the workdir: $out"
rm "$X/h/w/pick"; ln -s two "$X/h/w/pick"
out=$(excl nothing true) || fail "a retargeted link: $out"
expect "a link pointed elsewhere moves the key" 2 "$(keys)"
rm -rf "$XDG_CACHE_HOME/spin/native"
out=$(excl nothing true) || fail "a link: $out"
rm "$X/h/w/pick"; echo two > "$X/h/w/pick"
out=$(excl nothing true) || fail "a file in a link's place: $out"
expect "a file that reads as a link's text moves the key" 2 "$(keys)"
mkdir -p "$X/h/w/tmp"; rm -rf "$XDG_CACHE_HOME/spin/native"
for i in 1 2; do
  rm -rf "$X/app/build"
  out=$(cd "$X/app" && TMPDIR="$X/h/w/tmp" "$SPIN" build 2>&1) || fail "TMPDIR in the workdir: $out"
done
expect "TMPDIR in the workdir keeps the key" 1 "$(keys)"
rm -rf "$X/h/w/tmp" "$X/h/w/one" "$X/h/w/two" "$X/h/w/pick" "$X/h/w/dangling"
[ -f "$X/out/keep" ] || fail "an exclude removed what a link points to"
mkdir -p "$X/h/w/my dir" "$X/h/w/cache..old"
out=$(excl 'my\ dir cache..old' "test ! -e 'my dir' && test ! -e cache..old") || fail "exclude with an escaped space and dots: $out"
# a run of stars does not recurse
mkdir -p "$X/h/w/one/two" && : > "$X/h/w/one/drop" && : > "$X/h/w/one/two/drop"
out=$(excl '***/drop' 'test ! -e one/drop && test -e one/two/drop') || fail "a run of stars in an exclude: $out"
# what is removed is what the key leaves out: a change to a kept file rebuilds,
# one to an excluded file does not
mkdir -p "$X/h/w/bd/sub" && echo 1 > "$X/h/w/bd/sub/kept" && echo 1 > "$X/h/w/bd/gone"
out=$(excl 'bd/g*' 'test -e bd/sub/kept') || fail "exclude by glob: $out"
echo 2 > "$X/h/w/bd/sub/kept"
out=$(excl 'bd/g*' 'test -e bd/sub/kept')
case "$out" in *"native h: "*) ;; *) fail "a change to a kept file did not rebuild: $out" ;; esac
echo 2 > "$X/h/w/bd/gone"
out=$(excl 'bd/g*' 'test -e bd/sub/kept')
case "$out" in *"native h: "*) fail "a change to an excluded file rebuilt: $out" ;; esac
echo 1 > "$X/h/w/bd/sub/gone"
out=$(excl '*/sub' 'test ! -e bd/sub') || fail "exclude of a directory: $out"
echo 3 > "$X/h/w/bd/sub/kept"
out=$(excl '*/sub' 'test ! -e bd/sub')
case "$out" in *"native h: "*) fail "a change under an excluded directory rebuilt: $out" ;; esac
# (a "*" stops at "/": a file two levels down is kept, so it is in the key)
mkdir -p "$X/h/w/bd/deep/sub" && echo 1 > "$X/h/w/bd/deep/sub/kept"
out=$(excl "*/sub" "test -e bd/deep/sub/kept") || fail "exclude of a directory: $out"
echo 2 > "$X/h/w/bd/deep/sub/kept"
out=$(excl "*/sub" "test -e bd/deep/sub/kept")
case "$out" in *"native h: "*) ;; *) fail "a change to a file the exclude keeps did not rebuild: $out" ;; esac
# ".." in an artifact is refused, and so is a link that leads out of the workdir
art() { # art <artifact> <command of the build step>
  printf '[package]\nname = "h"\n\n[[build]]\nworkdir = "w"\ncommand = "%s"\nartifacts = ["%s"]\n' "$2" "$1" > "$X/h/spin.toml"
  rm -rf "$X/app/build"
  (cd "$X/app" && "$SPIN" build 2>&1)
}
mkdir -p "$X/h/w/s"
if out=$(art 's/../b' 'cp a b'); then fail "an artifact with .."; fi
case "$out" in *"may not leave"*) ;; *) fail "an artifact with ..: $out" ;; esac
echo secret > "$X/out/secret"
for bad in "made/secret ln -s '$X/out' made" "made ln -s '$X/out/secret' made"; do
  rm -rf "$XDG_CACHE_HOME/spin/native"
  if out=$(art "${bad%% *}" "${bad#* }"); then fail "an artifact through a link left the workdir: $bad"; fi
  case "$out" in *"through a link"*) ;; *) fail "an artifact through a link: $out" ;; esac
done
out=$(art made 'mkdir d && cp a d/f && ln -s d/f made') || fail "a link that stays inside as an artifact: $out"
# a version may spell "~"
printf '[package]\nname = "h"\nversion = "1.0.0~rc1"\n' > "$X/h/spin.toml"
(cd "$X/app" && "$SPIN" vendor >/dev/null 2>&1) || fail "a version with ~"
[ -d "$X/app/vendor/packages/h-1.0.0~rc1" ] || fail "a version with ~: vendor"
# spin flags: ( ) and a quote stay as written for a $(spin flags)
mkdir -p "$WORK/p(a)'s" && cd "$WORK/p(a)'s" && "$SPIN" new q >/dev/null && cd q
expect "flags of a path with ( ) and a quote" "--strict-require -I $(pwd -P)" "$("$SPIN" flags 2>/dev/null)"
cd "$SP/p"

# A dependency's name, version, directory and native build files are not shell
# syntax. Each `ran` below would be the file a command in one of them creates.
no_ran() { [ -z "$(find "$SP" -name ran -type f)" ] || fail "$1 ran as a command"; }
hostile() { # hostile <manifest lines>: a git dependency h whose tree is $SP/h
  git -C "$SP/h" init -q
  git -C "$SP/h" add -A
  git -C "$SP/h" -c user.email=spin@e2e -c user.name=spin-e2e commit -qm h
  rm -rf "$SP/p/spin.lock" "$SP/p/vendor" "$SP/p/build"
  printf '[package]\nname = "p"\n\n[dependencies]\nh = { git = "file://%s/h" }\n' "$SP" > "$SP/p/spin.toml"
}
printf 'puts 1\n' > bin/p.rb
mkdir -p "$SP/h"; : > "$SP/h/h.rb"
printf '[package]\nname = "h"\nversion = "1$(touch ran)"\n' > "$SP/h/spin.toml"
hostile
if out=$("$SPIN" build 2>&1); then fail "a version of shell syntax was built"; fi
case "$out" in *"h: not a version: "*) ;; *) fail "version of shell syntax: $out" ;; esac
"$SPIN" vendor >/dev/null 2>&1 || true
no_ran "a dependency's version"
rm -rf "$SP/h"; mkdir -p "$SP/h/\$(touch ran)"; : > "$SP/h/h.rb"; : > "$SP/h/\$(touch ran)/i.rb"
printf '[package]\nname = "h"\n\n[dependencies]\ni = { path = "$(touch ran)" }\n' > "$SP/h/spin.toml"
printf '[package]\nname = "i"\n' > "$SP/h/\$(touch ran)/spin.toml"
hostile
"$SPIN" build >/dev/null 2>&1 || fail "a directory named like a command: build"
"$SPIN" vendor >/dev/null 2>&1 || fail "a directory named like a command: vendor"
no_ran "a dependency's directory name"
rm -rf "$SP/h"; mkdir -p "$SP/h/\$(touch ran)" "$SP/h/pp"; : > "$SP/h/h.rb"; : > "$SP/h/\$(touch ran)/a"; : > "$SP/h/pp/\$(touch ran)"
printf '[package]\nname = "h"\n\n[[build]]\nworkdir = "$(touch ran)"\npatches = ["pp/*"]\ncommand = "cp a b"\nartifacts = ["b"]\n' > "$SP/h/spin.toml"
hostile
SPIN_ALLOW_NATIVE_BUILD= "$SPIN" build </dev/null >/dev/null 2>&1 && fail "a native build ran without consent"
no_ran "a native build's workdir or patch name"
# a name or version with "/" would lead the cache and vendor/packages elsewhere
mkdir -p "$SP/p/vendor/packages/t-x" "$SP/outside"; : > "$SP/outside/keep"
mkdir -p "$SP/h/t"; : > "$SP/h/h.rb"; : > "$SP/h/t/t.rb"
rm -rf "$SP/h"; mkdir -p "$SP/h/t"; : > "$SP/h/h.rb"; : > "$SP/h/t/t.rb"
printf '[package]\nname = "h"\n\n[dependencies]\nt = { path = "t" }\n' > "$SP/h/spin.toml"
printf '[package]\nname = "t"\nversion = "x/../../../../outside"\n' > "$SP/h/t/spin.toml"
hostile
mkdir -p "$SP/p/vendor/packages/t-x"
if out=$("$SPIN" vendor 2>&1); then fail "a version with a slash was vendored"; fi
[ -f "$SP/outside/keep" ] || fail "spin vendor removed a directory outside vendor/packages"
# an artifact or an exclude may not leave the workdir
for bad in 'exclude = ["../../*"]\nartifacts = ["b"]' 'artifacts = ["../../b"]' 'artifacts = ["../w/b"]' 'artifacts = ["d/../b"]' 'exclude = ["../w/a"]\nartifacts = ["b"]' 'exclude = ["d/../a"]\nartifacts = ["b"]' 'exclude = ["{..}/w/a"]\nartifacts = ["b"]'; do
  rm -rf "$SP/h"; mkdir -p "$SP/h/w"; : > "$SP/h/h.rb"; : > "$SP/h/w/a"
  printf '[package]\nname = "h"\n\n[[build]]\nworkdir = "w"\ncommand = "cp a b"\n'"$bad"'\n' > "$SP/h/spin.toml"
  hostile
  if out=$("$SPIN" build 2>&1); then fail "a native build left its workdir: $bad"; fi
  case "$out" in *"may not leave"*) ;; *) fail "leaving the workdir: $out" ;; esac
done
export XDG_CACHE_HOME="$WORK/cache" SPIN_ALLOW_NATIVE_BUILD="$SPIN_NATIVE_WAS"
cd "$WORK"

# --- offline with vendored copies ------------------------------------------------
# `spin vendor` removed a vendored copy and then copied from it.
VD="$WORK/vend"
mkdir -p "$VD/dep" "$VD/app/bin"
cd "$VD/dep"
printf '[package]\nname = "dep"\nversion = "1.0.0"\n' > spin.toml
printf 'module Dep\n  V = "vendored"\nend\n' > dep.rb
git init -q && git add -A && git -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v1
cd "$VD/app"
printf '[package]\nname = "app"\n\n[dependencies]\ndep = { git = "file://%s/dep" }\n' "$VD" > spin.toml
printf 'require "dep"\nputs Dep::V\n' > bin/app.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "vendored copies: vendor"
rm -rf "$XDG_CACHE_HOME/spin/packages"
"$SPIN" lock >/dev/null 2>&1 || fail "vendored copies: lock"
rm -rf "$XDG_CACHE_HOME/spin/packages"
SPIN_OFFLINE=1 "$SPIN" vendor >/dev/null 2>&1 || fail "vendored copies: offline vendor"
[ -f vendor/packages/dep-1.0.0/dep.rb ] || fail "offline vendor removed the copy it was copying from"
expect "offline run after offline vendor" vendored "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
V=vendor/packages
[ "$(ls -A $V)" = "dep-1.0.0" ] || fail "vendor left its temporary copy: $(ls -A $V)"
# a copy that stops half way leaves the old one, and nothing a search finds
if [ "$(id -u)" != 0 ]; then
  rm -rf "$XDG_CACHE_HOME/spin/packages"
  mkdir -p $V/dep-1.0.0/shut && chmod 000 $V/dep-1.0.0/shut
  if SPIN_OFFLINE=1 "$SPIN" vendor >/dev/null 2>&1; then fail "a copy that failed was vendored"; fi
  chmod 755 $V/dep-1.0.0/shut
  [ -f $V/dep-1.0.0/dep.rb ] || fail "a failed copy removed the old one"
  for d in $V/dep-*; do [ "$d" = "$V/dep-1.0.0" ] || fail "a failed copy left $d"; done
fi
# stopped between the two renames: the copy set aside comes back
rm -rf "$XDG_CACHE_HOME/spin/packages" $V/.dep-1.0.0.new
mv $V/dep-1.0.0 $V/.dep-1.0.0.old
expect "run after a stopped swap" vendored "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
[ -f $V/dep-1.0.0/dep.rb ] || fail "the copy set aside did not come back"
# in a vendor/packages that cannot be written the copy set aside stays there,
# said in a warning
if [ "$(id -u)" != 0 ]; then
  "$SPIN" lock >/dev/null 2>&1 || fail "cache for a read-only vendor"
  mv $V/dep-1.0.0 $V/.dep-1.0.0.old && chmod 555 $V
  out=$("$SPIN" run 2>&1) || fail "a read-only vendor/packages: $out"
  case "$out" in *"spin: warning: cannot restore"*) ;; *) fail "a read-only vendor/packages: $out" ;; esac
  chmod 755 $V && mv $V/.dep-1.0.0.old $V/dep-1.0.0
  # an execute-only vendor/packages warns on recovery and runs
  chmod 111 $V
  out=$("$SPIN" run 2>&1) || fail "an execute-only vendor/packages: $out"
  case "$out" in *"spin: warning: cannot read"*) ;; *) fail "an execute-only vendor/packages: $out" ;; esac
  expect "run with execute-only vendor/packages" vendored "$(printf '%s\n' "$out" | tail -1)"
  chmod 755 $V
fi
# a copy made by hand is taken when spin made none
mv $V/dep-1.0.0 $V/dep-mine && rm $V/dep-mine/.spin-sha spin.lock
rm -rf "$XDG_CACHE_HOME/spin/packages"
expect "a hand-made copy, offline" vendored "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
rm $V/dep-mine/spin.toml
expect "a hand-made copy without spin.toml" vendored "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
rm -rf $V/dep-mine spin.lock && "$SPIN" vendor >/dev/null 2>&1 || fail "vendor after a hand-made copy"
# when the exact-name copy has another commit, a hand-made copy stamped for
# the locked commit is taken offline, while a copy for another package is rejected
cd "$VD/dep"
SHA_A=$(git rev-parse HEAD)
printf 'module Dep\n  V = "commit-b"\nend\n' > dep.rb
git add -A && git -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v2
cd "$VD/app"
rm -rf $V/dep-1.0.0 spin.lock && "$SPIN" vendor >/dev/null 2>&1 && "$SPIN" lock >/dev/null 2>&1 || fail "vendor+lock commit B"
mv $V/dep-1.0.0 $V/dep-mine
mkdir -p $V/dep-1.0.0
printf '[package]\nname = "dep"\nversion = "1.0.0"\n' > $V/dep-1.0.0/spin.toml
printf 'module Dep\n  V = "commit-a"\nend\n' > $V/dep-1.0.0/dep.rb
printf '%s\n' "$SHA_A" > $V/dep-1.0.0/.spin-sha
rm -rf "$XDG_CACHE_HOME/spin/packages"
expect "hand-made copy matches locked commit when exact copy is stale" commit-b "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
printf '[package]\nname = "other"\nversion = "1.0.0"\n' > $V/dep-mine/spin.toml
if SPIN_OFFLINE=1 "$SPIN" run >/dev/null 2>&1; then fail "a copy for another package matched the locked commit"; fi
# an exact-name copy for another package (dep-2.0.0) is also rejected when dep-1.0.0 is stale
mv $V/dep-mine $V/dep-2.0.0
printf '[package]\nname = "other"\nversion = "2.0.0"\n' > $V/dep-2.0.0/spin.toml
if out=$(SPIN_OFFLINE=1 "$SPIN" run 2>&1); then fail "dep-2.0.0 for another package matched the locked commit: $out"; fi
case "$out" in *"--offline: dep not in cache or vendor"*) ;; *) fail "unexpected error for dep-2.0.0 naming other: $out" ;; esac
rm -rf $V/dep-2.0.0 $V/dep-1.0.0 spin.lock && "$SPIN" vendor >/dev/null 2>&1 || fail "restore vendor after commit-b check"
# an emptied path dependency takes its version from its one copy
mkdir -p "$VD/vlib" "$VD/vapp/bin"
printf '[package]\nname = "vlib"\nversion = "1.2.0"\n' > "$VD/vlib/spin.toml"
printf 'module Vlib\n  V = "1.2"\nend\n' > "$VD/vlib/vlib.rb"
cd "$VD/vapp"
printf '[dependencies]\nvlib = { path = "../vlib" }\n' > spin.toml
printf 'require "vlib"\nputs Vlib::V\n' > bin/vapp.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor of a versioned path dependency"
rm -rf "$VD/vlib" && mkdir "$VD/vlib"
expect "an emptied versioned path dependency runs" 1.2 "$("$SPIN" run 2>/dev/null | tail -1)"
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor of an emptied versioned path dependency"
expect "its vendor/packages" vlib-1.2.0 "$(ls -A vendor/packages)"
cp -R vendor/packages/vlib-1.2.0 vendor/packages/vlib-1.3.0
sed 's/1\.2\.0/1.3.0/' vendor/packages/vlib-1.2.0/spin.toml > vendor/packages/vlib-1.3.0/spin.toml
# with two copies neither is picked: the empty folder is selected, so requiring vlib fails
rm -rf build
if "$SPIN" run >"$WORK/vambig.out" 2>&1; then
  fail "an emptied path dependency with two copies picked one: $(cat "$WORK/vambig.out")"
fi
grep -q 'vlib' "$WORK/vambig.out" || fail "two copies error omitted vlib: $(cat "$WORK/vambig.out")"
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor with two copies"
[ -f vendor/packages/vlib-1.2.0/vlib.rb ] && [ -f vendor/packages/vlib-1.3.0/vlib.rb ] || fail "vendor with two copies removed one"
# same when one of the two copies is vlib-0.0.0
mv vendor/packages/vlib-1.3.0 vendor/packages/vlib-0.0.0
sed 's/1\.3\.0/0.0.0/' vendor/packages/vlib-0.0.0/spin.toml > vendor/packages/vlib-0.0.0/spin.toml.tmp && mv vendor/packages/vlib-0.0.0/spin.toml.tmp vendor/packages/vlib-0.0.0/spin.toml
rm -rf build
if "$SPIN" run >"$WORK/vambig0.out" 2>&1; then
  fail "an emptied path dependency with vlib-0.0.0 and vlib-1.2.0 picked one: $(cat "$WORK/vambig0.out")"
fi
grep -q 'vlib' "$WORK/vambig0.out" || fail "two copies including 0.0.0 error omitted vlib: $(cat "$WORK/vambig0.out")"
rm -rf vendor
# an empty folder with no copy, as a freshly made one, resolves as 0.0.0
out=$("$SPIN" vendor 2>&1) || fail "vendor of an empty folder: $out"
case "$out" in *"spin: warning: "*"is empty; not vendoring vlib"*) ;; *) fail "vendor of an empty folder: $out" ;; esac
[ -z "$(ls -A vendor/packages 2>/dev/null)" ] || fail "an empty folder was vendored"
rm -f spin.lock
"$SPIN" lock >/dev/null 2>&1 || fail "lock of a freshly made path folder"
grep -q '^version = "0.0.0"$' spin.lock || fail "a freshly made path folder: version"
printf 'puts 1\n' > bin/vapp.rb
expect "a freshly made path folder builds" 1 "$("$SPIN" run 2>/dev/null | tail -1)"
for c in fetch tree list flags build; do "$SPIN" $c >/dev/null 2>&1 || fail "$c with a freshly made path folder"; done
mkdir "$VD/new"
"$SPIN" add new --path ../new >/dev/null 2>&1 || fail "add of a freshly made path folder"
cd "$VD/app"
# a path dependency is read live, whatever copy vendor/ holds
mkdir -p "$VD/lib" "$VD/papp/bin"
printf '[package]\nname = "lib"\n' > "$VD/lib/spin.toml"
printf 'module Lib\n  V = "old"\nend\n' > "$VD/lib/lib.rb"
cd "$VD/papp"
printf '[package]\nname = "papp"\n\n[dependencies]\nlib = { path = "../lib" }\n' > spin.toml
printf 'require "lib"\nputs Lib::V\n' > bin/papp.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor of a path dependency"
printf 'module Lib\n  V = "edited"\nend\n' > "$VD/lib/lib.rb"
expect "a vendored path dependency is read live" edited "$("$SPIN" run 2>/dev/null | tail -1)"
rm -rf "$VD/lib" && mkdir "$VD/lib"
expect "an emptied path dependency builds from its copy" old "$("$SPIN" run 2>/dev/null | tail -1)"
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor with an emptied path dependency"
expect "vendor keeps the copy of an emptied path dependency" old "$("$SPIN" run 2>/dev/null | tail -1)"
# a live path dependency uses its own .rbs signatures and excludes the stale vendored copy
mkdir -p "$VD/rlib" "$VD/rapp/bin"
printf '[package]\nname = "rlib"\n' > "$VD/rlib/spin.toml"
printf 'module Rlib\n  def self.val\n    1\n  end\nend\n' > "$VD/rlib/rlib.rb"
printf 'module Rlib\n  def self.val: () -> Integer\nend\n' > "$VD/rlib/rlib.rbs"
cd "$VD/rapp"
printf '[package]\nname = "rapp"\n\n[dependencies]\nrlib = { path = "../rlib" }\n' > spin.toml
printf 'require "rlib"\nputs Rlib.val\n' > bin/rapp.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor of a path dependency with rbs"
printf 'module Rlib\n  def self.val\n    "live"\n  end\nend\n' > "$VD/rlib/rlib.rb"
printf 'module Rlib\n  def self.val: () -> String\nend\n' > "$VD/rlib/rlib.rbs"
sleep 1.1
expect "live path dependency uses live rbs" live "$("$SPIN" run 2>/dev/null | tail -1)"
sleep 1.1
touch vendor/packages/rlib-0.0.0/rlib.rbs
out=$("$SPIN" build 2>&1) || fail "build after touching stale vendored rbs: $out"
case "$out" in *"(up to date)"*) ;; *) fail "touching stale vendored rbs rebuilt the executable: $out" ;; esac
sleep 1.1
printf 'module Rlib\n  def self.val: () -> Integer\nend\n' > "$VD/rlib/rlib.rbs"
if "$SPIN" build >/dev/null 2>&1; then fail "editing live rbs did not recheck signatures"; fi
# emptying the live path switches both source and signatures to the vendored copy
rm -rf "$VD/rlib" && mkdir "$VD/rlib"
expect "emptied path dependency uses vendored rbs" 1 "$("$SPIN" run 2>/dev/null | tail -1)"
# nested dependencies: parent precedes parent/child; child's build/ and vendor/packages/ are excluded
mkdir -p "$VD/nested/parent/child/build" "$VD/nested/parent/child/vendor/packages/x" "$VD/nested/app/bin"
printf '[package]\nname = "aparent"\n' > "$VD/nested/parent/spin.toml"
printf 'module Aparent\n  def self.val\n    "p"\n  end\nend\n' > "$VD/nested/parent/aparent.rb"
printf 'module Aparent\n  def self.val: () -> String\nend\n' > "$VD/nested/parent/aparent.rbs"
printf '[package]\nname = "zchild"\n' > "$VD/nested/parent/child/spin.toml"
printf 'module Zchild\n  def self.val\n    "c"\n  end\nend\n' > "$VD/nested/parent/child/zchild.rb"
printf 'module Zchild\n  def self.val: () -> String\nend\n' > "$VD/nested/parent/child/zchild.rbs"
printf 'module Zchild\n  def self.val: () -> Integer\nend\n' > "$VD/nested/parent/child/build/bad.rbs"
printf 'module Zchild\n  def self.val: () -> Integer\nend\n' > "$VD/nested/parent/child/vendor/packages/x/bad.rbs"
cd "$VD/nested/app"
printf '[package]\nname = "napp"\n\n[dependencies]\naparent = { path = "../parent" }\nzchild = { path = "../parent/child" }\n' > spin.toml
printf 'require "aparent"\nrequire "zchild"\nputs Aparent.val + ":" + Zchild.val\n' > bin/napp.rb
expect "nested dep excludes child build and vendor/packages" p:c "$("$SPIN" run 2>/dev/null | tail -1)"
out=$("$SPIN" flags 2>&1) || fail "nested dep flags: $out"
case "$out" in *zchild.rbs*) ;; *) fail "nested dep omitted zchild.rbs: $out" ;; esac
case "$out" in *bad.rbs*) fail "nested dep included bad.rbs: $out" ;; esac
# symlinked dependency build/ and vendor/packages/ exclusions are normalized before walking
mkdir -p "$VD/symex/dep/vendor" "$VD/symex/ext_build" "$VD/symex/ext_vpkgs/x" "$VD/symex/app/bin"
printf '[package]\nname = "sdep"\n' > "$VD/symex/dep/spin.toml"
printf 'module Sdep\n  def self.val\n    "ok"\n  end\nend\n' > "$VD/symex/dep/sdep.rb"
printf 'module Sdep\n  def self.val: () -> String\nend\n' > "$VD/symex/dep/sdep.rbs"
printf 'module Sdep\n  def self.val: () -> Integer\nend\n' > "$VD/symex/ext_build/bad.rbs"
printf 'module Sdep\n  def self.val: () -> Integer\nend\n' > "$VD/symex/ext_vpkgs/x/bad.rbs"
ln -s "$VD/symex/ext_build" "$VD/symex/dep/build"
ln -s "$VD/symex/ext_vpkgs" "$VD/symex/dep/vendor/packages"
cd "$VD/symex/app"
printf '[package]\nname = "sxapp"\n\n[dependencies]\nsdep = { path = "../dep" }\n' > spin.toml
printf 'require "sdep"\nputs Sdep.val\n' > bin/sxapp.rb
expect "symlinked dep build and vendor/packages excluded" ok "$("$SPIN" run 2>/dev/null | tail -1)"
out=$("$SPIN" flags 2>&1) || fail "symlinked dep flags: $out"
case "$out" in *sdep.rbs*) ;; *) fail "symlinked dep did not pass individual sdep.rbs: $out" ;; esac
case "$out" in *bad.rbs*) fail "symlinked dep included bad.rbs: $out" ;; esac
# a symlink path source is vendored as a real directory snapshot, preserving internal links
mkdir -p "$VD/sreal" "$VD/sapp/bin"
printf '[package]\nname = "slib"\n' > "$VD/sreal/spin.toml"
printf 'module Slib\n  V = "snap"\nend\n' > "$VD/sreal/slib.rb"
ln -s slib.rb "$VD/sreal/link"
ln -s "$VD/sreal" "$VD/slink"
cd "$VD/sapp"
printf '[dependencies]\nslib = { path = "../slink" }\n' > spin.toml
printf 'require "slib"\nputs Slib::V\n' > bin/sapp.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "vendor of a symlink path source"
[ ! -L vendor/packages/slib-0.0.0 ] && [ -d vendor/packages/slib-0.0.0 ] || fail "symlink path source was vendored as a symlink"
[ -f vendor/packages/slib-0.0.0/slib.rb ] && [ -L vendor/packages/slib-0.0.0/link ] || fail "symlink path source copy is not whole"
# a package with a read-only folder is vendored again and again
mkdir -p "$VD/ro/shut" "$VD/roapp/bin"
printf '[package]\nname = "ro"\n' > "$VD/ro/spin.toml"
: > "$VD/ro/ro.rb"; : > "$VD/ro/shut/a"; chmod 555 "$VD/ro/shut"
cd "$VD/roapp"
printf '[dependencies]\nro = { path = "../ro" }\n' > spin.toml
printf 'puts 1\n' > bin/roapp.rb
for i in 1 2 3; do
  out=$("$SPIN" vendor 2>&1) || fail "vendor of a read-only folder, run $i: $out"
  [ "$(ls -A vendor/packages)" = "ro-0.0.0" ] || fail "read-only folder, run $i left: $(ls -A vendor/packages)"
done
chmod -R u+w "$VD/ro" vendor
cd "$WORK"

# one package's name is the start of another's: "aa-*" finds aa-bb's copy too
NP="$WORK/prefix"
mkdir -p "$NP/app/bin"
for n in aa aa-bb aa-0.0.0; do
  m=$(echo "$n" | tr -- '-.' '__')
  mkdir -p "$NP/$n" && cd "$NP/$n"
  printf '[package]\nname = "%s"\n' "$n" > spin.toml
  printf 'module M_%s\n  V = "%s"\nend\n' "$m" "$n" > "$n.rb"
  git init -q && git add -A && git -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v1
done
cd "$NP/app"
printf '[dependencies]\naa = { git = "file://%s/aa" }\naa-bb = { git = "file://%s/aa-bb" }\naa-0.0.0 = { git = "file://%s/aa-0.0.0" }\n' "$NP" "$NP" "$NP" > spin.toml
printf 'require "aa"\nrequire "aa-bb"\nrequire "aa-0.0.0"\nputs M_aa::V\nputs M_aa_bb::V\nputs M_aa_0_0_0::V\n' > bin/app.rb
"$SPIN" vendor >/dev/null 2>&1 || fail "prefixed names: vendor"
rm -rf spin.lock
for cache in warm empty; do
  [ "$cache" = empty ] && rm -rf "$XDG_CACHE_HOME/spin/packages"
  out=$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -3 | tr '\n' ' ')
  expect "prefixed names, offline with no lock, $cache cache" "aa aa-bb aa-0.0.0 " "$out"
done
# a copy whose version was edited by hand is still that package's copy
echo 'version = "2.0.0"' >> vendor/packages/aa-0.0.0/spin.toml
rm -rf spin.lock
out=$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -3 | tr '\n' ' ')
expect "a copy with an edited version, offline" "aa aa-bb aa-0.0.0 " "$out"
cd "$WORK"

# a project inside the library it depends on: the copy leaves vendor/packages out
HL="$WORK/holds"
mkdir -p "$HL/lib/examples/app/bin" "$HL/lib/examples/other" "$HL/dep"
printf '[package]\nname = "lib"\n' > "$HL/lib/spin.toml"
printf 'module Lib\n  V = "lib"\nend\n' > "$HL/lib/lib.rb"
printf '[package]\nname = "zdep"\n' > "$HL/dep/spin.toml"
: > "$HL/dep/zdep.rb"; : > "$HL/lib/.hidden"; : > "$HL/lib/examples/other/o"; ln -s lib.rb "$HL/lib/link"
cd "$HL/lib/examples/app"
printf '[dependencies]\nlib = { path = "../.." }\nzdep = { path = "%s/dep" }\n' "$HL" > spin.toml
printf 'require "lib"\nputs Lib::V\n' > bin/app.rb
chmod 555 "$HL/lib/examples"
copy=vendor/packages/lib-0.0.0
for i in 1 2; do
  out=$("$SPIN" vendor 2>&1) || fail "vendor of a library that holds the project, run $i: $out"
  [ -f $copy/lib.rb ] && [ -f $copy/.hidden ] && [ -L $copy/link ] && [ -f $copy/examples/other/o ] && [ -f $copy/examples/app/spin.toml ] || fail "held project, run $i: the copy is not whole"
  [ -d $copy/examples/app/vendor ] && [ ! -e $copy/examples/app/vendor/packages ] || fail "held project, run $i: the copy holds vendor/packages"
  [ -z "$(find $copy/examples -prune -perm -200)" ] || fail "held project, run $i: a folder's mode changed"
  [ -d vendor/packages/zdep-0.0.0 ] || fail "held project, run $i: the next dependency was not vendored"
done
expect "a project inside its dependency runs" lib "$("$SPIN" run 2>/dev/null | tail -1)"
# a vendor/packages that cannot be written ends in spin's own words
if [ "$(id -u)" != 0 ]; then
  chmod 555 vendor/packages
  if out=$("$SPIN" vendor 2>&1); then fail "vendored into a read-only vendor/packages"; fi
  case "$out" in *Errno::*) fail "a read-only vendor/packages inside the source: $out" ;; *"spin: cannot vendor lib: "*) ;; *) fail "a read-only vendor/packages inside the source: $out" ;; esac
  chmod 755 vendor/packages
fi
chmod -R u+w "$HL/lib" vendor
cd "$WORK"

# a folder that names another package gives way to one that names this one
HN="$WORK/named"
mkdir -p "$HN/app/bin" "$HN/app/vendor/packages/aa-0.0.0" "$HN/app/vendor/packages/aa-mine"
cd "$HN/app"
printf '[package]\nname = "aa-bb"\n' > vendor/packages/aa-0.0.0/spin.toml
printf 'module Aa\n  V = "bb"\nend\n' > vendor/packages/aa-0.0.0/aa.rb
printf '[package]\nname = "aa"\n' > vendor/packages/aa-mine/spin.toml
printf 'module Aa\n  V = "mine"\nend\n' > vendor/packages/aa-mine/aa.rb
printf '[dependencies]\naa = { git = "file://%s/nowhere" }\n' "$HN" > spin.toml
printf 'require "aa"\nputs Aa::V\n' > bin/app.rb
expect "a folder naming another package gives way" mine "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"
# the build reads the copy the resolver took, also one that gives no name
rm vendor/packages/aa-mine/spin.toml && rm -rf build spin.lock
expect "and to a hand-made one with no name" mine "$(SPIN_OFFLINE=1 "$SPIN" run 2>/dev/null | tail -1)"

# an emptied path dependency is built from its copy; what only the copy
# declares is not resolved
HE="$WORK/emptied"
mkdir -p "$HE/lib" "$HE/app/bin"
printf '[package]\nname = "lib"\n\n[dependencies]\nmissing = "*"\nhelper = { path = "../helper" }\n' > "$HE/lib/spin.toml"
printf 'module Lib\n  V = "copy"\nend\n' > "$HE/lib/lib.rb"
mkdir -p "$HE/helper" && printf '[package]\nname = "helper"\n' > "$HE/helper/spin.toml"
cd "$HE/app"
printf '[dependencies]\nlib = { path = "../lib" }\n' > spin.toml
printf 'require "lib"\nputs Lib::V\n' > bin/app.rb
mkdir -p vendor/packages && cp -R "$HE/lib" vendor/packages/lib-0.0.0
rm -rf "$HE/lib" "$HE/helper" && mkdir "$HE/lib"
expect "an emptied path dependency whose copy declares more" copy "$(SPIN_OFFLINE=1 SPIN_INDEX="file://$HE/none" XDG_CACHE_HOME="$HE/cache" "$SPIN" run 2>/dev/null | tail -1)"

# the copy set aside is kept while nothing has taken its place
if [ "$(id -u)" != 0 ]; then
  mkdir -p "$HE/sib" && printf '[package]\nname = "sib"\n' > "$HE/sib/spin.toml" && : > "$HE/sib/sib.rb"
  printf '[dependencies]\nsib = { path = "../sib" }\n' > spin.toml
  rm -rf vendor spin.lock && "$SPIN" vendor >/dev/null 2>&1 || fail "vendor of sib"
  V=vendor/packages
  mv $V/sib-0.0.0 $V/.sib-0.0.0.old && chmod 555 $V
  if out=$("$SPIN" vendor 2>&1); then fail "vendored over the only copy"; fi
  chmod 755 $V
  [ -f $V/.sib-0.0.0.old/sib.rb ] || fail "vendor removed the only copy of sib: $out"
fi
cd "$WORK"

# an emptied path dependency beside another package's folder
FC="$WORK/foreign"
mkdir -p "$FC/aa" "$FC/app/bin" "$FC/app/vendor/packages/aa-0.0.0" "$FC/app/vendor/packages/aa-mine"
cd "$FC/app"
printf '[dependencies]\naa = { path = "../aa" }\n' > spin.toml
printf 'require "aa"\nputs Aa::V\n' > bin/app.rb
printf '[package]\nname = "aa-bb"\n' > vendor/packages/aa-0.0.0/spin.toml
printf 'module Aa\n  V = "bb"\nend\n' > vendor/packages/aa-0.0.0/aa.rb
printf '[package]\nname = "aa"\nversion = "1.0.0"\n' > vendor/packages/aa-mine/spin.toml
printf 'module Aa\n  V = "mine"\nend\n' > vendor/packages/aa-mine/aa.rb
expect "an emptied path dependency takes the folder that names it" mine "$("$SPIN" run 2>/dev/null | tail -1)"
rm -rf vendor/packages/aa-mine vendor/packages/aa-0.0.0/aa.rb build spin.lock
mv vendor/packages/aa-0.0.0 vendor/packages/aa-1.0.0
printf 'version = "1.0.0"\n' >> vendor/packages/aa-1.0.0/spin.toml
if out=$("$SPIN" run 2>&1); then fail "built from another package's copy"; fi
case "$out" in "spin: dependency aa: "*" is a copy of aa-bb"*) ;; *) fail "only another package's copy: $out" ;; esac

# the cached source a build resolved is not replaced by another package's folder
FK="$WORK/keyed"
mkdir -p "$FK/dep" "$FK/app/bin"
cd "$FK/dep"
printf '[package]\nname = "spinel-aa"\n' > spin.toml
printf 'module Aa\n  V = "upstream"\nend\n' > aa.rb
git init -q && git add -A && git -c user.email=spin@e2e -c user.name=spin-e2e commit -qm v1
cd "$FK/app"
printf '[dependencies]\naa = { git = "file://%s/dep" }\n' "$FK" > spin.toml
printf 'require "aa"\nputs Aa::V\n' > bin/app.rb
"$SPIN" lock >/dev/null 2>&1 || fail "lock of a dependency under another key"
mkdir -p vendor/packages/aa-0.0.0
printf '[package]\nname = "aa-bb"\n' > vendor/packages/aa-0.0.0/spin.toml
printf 'module Aa\n  V = "bb"\nend\n' > vendor/packages/aa-0.0.0/aa.rb
expect "another package's folder beside a cached source" upstream "$("$SPIN" run 2>/dev/null | tail -1)"

# a path dependency rooted directly at vendor/packages keeps its own RBS
VP="$WORK/vpkgs_root_dep"
mkdir -p "$VP/app/bin" "$VP/app/vendor/packages"
cd "$VP/app"
printf '[dependencies]\ndep = { path = "vendor/packages" }\n' > spin.toml
printf 'require "dep"\nputs Dep.val\n' > bin/app.rb
printf 'module Dep\n  def self.val = "ok"\nend\n' > vendor/packages/dep.rb
printf 'module Dep\n  def self.val: () -> String\nend\n' > vendor/packages/dep.rbs
out=$("$SPIN" flags 2>&1) || fail "flags for path = vendor/packages: $out"
case "$out" in *"--rbs"*"vendor/packages"*) ;; *) fail "vendor/packages path dep missing --rbs: $out" ;; esac
expect "path = vendor/packages runs with its RBS" ok "$("$SPIN" run 2>/dev/null | tail -1)"
cd "$WORK"

echo "spin-e2e: ALL GREEN"
