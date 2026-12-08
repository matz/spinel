#!/bin/sh
# N live methods each appending twice to a frozen-literal String local with `<<`.
# an_phase_storage's frozen-string-literal check must look up only `<<` calls
# and each local's own writes rather than scanning the whole table per call.
n=${1:-200}
i=0
while [ "$i" -lt "$n" ]; do
  echo "def f$i; s = \"a\"; s << \"b\"; s << \"c\"; s; end"
  i=$((i + 1))
done
i=0
while [ "$i" -lt "$n" ]; do
  echo "f$i"
  i=$((i + 1))
done
