#!/bin/sh
# Autoloads registered subclass first: each file's load moves ahead of the
# one whose class is under its constant. The moves stopped after 64, so in a
# longer chain a class opened under a constant whose file had not loaded.
# Checks a chain of 80, alone and beside a const_missing that makes all its
# files reach each other. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/autoload-long-chain.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

n=80
{
  echo 'module Kit'
  i=1
  while [ "$i" -le "$n" ]; do
    echo "  autoload :C$i, File.expand_path(\"c$i\", __dir__)"
    sup=''
    [ "$i" -eq "$n" ] || sup=" < C$((i + 1))"
    printf 'module Kit\n  class C%s%s\n    def m%s = %s\n    def self.also(n, m) = alias_method(n, m)\n  end\nend\n' "$i" "$sup" "$i" "$i" > "$tmp/c$i.rb"
    i=$((i + 1))
  done
  printf 'end\nputs Kit::C1.new.m%s\n' "$n"
} > "$tmp/plain.rb"
{
  printf 'class Finder\n  def self.const_missing(name) = ::Object.const_get(name)\nend\n'
  cat "$tmp/plain.rb"
} > "$tmp/missing.rb"
for p in plain missing; do
  if ! "$SPINEL" "$tmp/$p.rb" -o "$tmp/$p" > "$tmp/log" 2>&1; then
    tail -n 5 "$tmp/log" >&2
    echo "autoload-long-chain-test: FAIL ($p.rb did not compile)"
    exit 1
  fi
  "$tmp/$p" > "$tmp/out" 2>&1 || true
  grep -qx "$n" "$tmp/out" || {
    head -n 3 "$tmp/out" >&2
    echo "autoload-long-chain-test: FAIL ($p.rb: a class was opened before the file of its superclass loaded)"
    exit 1
  }
done
echo "autoload-long-chain-test: pass"
