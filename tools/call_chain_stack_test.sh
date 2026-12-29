#!/bin/sh
# One append chain of 7000 links (`s << "x0" << "x1" ...`) compiles under an
# 8 MiB stack, the default on Linux and macOS. infer_type took five C frames
# a link, about 1.4 KiB, and walk_scope_in one of up to 1.8 KiB: the chain
# overflowed at about 5800 links on macOS arm64 and 4600 on Linux aarch64.
# Both compile about 10200 links since. Run from the Spinel root.
set -eu
. "$(dirname "$0")/lib_test.sh"
SPINEL=${SPINEL:-bin/spinel}
sp_mktemp_dir tmp call-chain-stack build

sh test/scale/shovel_chain.sh 7000 > "$tmp/chain.rb"
sp_stack_compile call-chain-stack-test 8192 "$tmp/chain.rb" "$tmp/chain.c" "$tmp/chain.log" \
  "a 7000-link << chain did not compile with an 8192 KiB stack"
echo "call-chain-stack-test: pass"
