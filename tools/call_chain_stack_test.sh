#!/bin/sh
# One append chain of 7000 links (`s << "x0" << "x1" ...`) compiles under an
# 8 MiB stack, the default on Linux and macOS. infer_type took five C frames
# a link, about 1.4 KiB, and walk_scope_in one of up to 1.8 KiB: the chain
# overflowed at about 5800 links on macOS arm64 and 4600 on Linux aarch64.
# Both compile about 10200 links since. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/call-chain-stack.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

sh test/scale/shovel_chain.sh 7000 > "$tmp/chain.rb"
if ! (ulimit -s 8192 && exec "$SPINEL" "$tmp/chain.rb" -c -o "$tmp/chain.c") > "$tmp/chain.log" 2>&1; then
  tail -5 "$tmp/chain.log"
  echo "call-chain-stack-test: FAIL (a 7000-link << chain did not compile with an 8192 KiB stack)"
  exit 1
fi
[ -s "$tmp/chain.c" ] || { echo "call-chain-stack-test: FAIL (no C written)"; exit 1; }
echo "call-chain-stack-test: pass"
