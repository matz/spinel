#!/bin/sh
# N exclusive-arm `unless defined?(C_i)` guards.
# desugar_engine_branches must use nt_parents / nt_within and indexed constant
# tables rather than scanning the full AST per guard.
n=${1:-100}
i=0
while [ "$i" -lt "$n" ]; do
  echo "if ARGV.size > 0; class C$i; end; else; unless defined?(C$i); class C$i; end; end; end"
  i=$((i + 1))
done
echo "p 1"
