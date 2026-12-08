#!/bin/sh
# N classes whose ivar widens to poly under --int-overflow=promote while their
# <=> reader keeps its return type until an_phase_reconcile_check. Walking all
# CallNodes per widened scope grew quadratically; walking each widened name's
# calls once per round with a widened_sc[] bitmap keeps it linear.
n=${1:-100}
i=0
while [ "$i" -lt "$n" ]; do
  echo "class T$i; def initialize; @a = 7; end; def <=>; @a; end; end"
  i=$((i + 1))
done
i=0
while [ "$i" -lt "$n" ]; do
  echo "t$i = T$i.new; p t$i.<=>()"
  i=$((i + 1))
done
