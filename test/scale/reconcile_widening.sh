#!/bin/sh
# N classes whose ivar widens to poly under --int-overflow=promote while their
# <=> reader keeps its return type until an_phase_reconcile_check, plus an
# N-link tail-call return chain seeded by one ivar reader. Walking all
# CallNodes per widened scope or rescanning all scopes per chain link grew
# quadratically; indexed callers + ts_deps keep both linear.
n=${1:-100}
i=0
while [ "$i" -lt "$n" ]; do
  echo "class T$i; def initialize; @a = 7; end; def <=>; @a; end; end"
  i=$((i + 1))
done
echo "class Chain"
echo "  def initialize; @v = 7; end"
echo "  def f0; @v; end"
i=1
while [ "$i" -lt "$n" ]; do
  echo "  def f$i; f$((i - 1)); end"
  i=$((i + 1))
done
echo "end"
i=0
while [ "$i" -lt "$n" ]; do
  echo "t$i = T$i.new; p t$i.<=>()"
  i=$((i + 1))
done
echo "ch = Chain.new; p ch.f$((n - 1))"
