#!/bin/sh
# n `x = begin; k; rescue => e; 0; end` in one scope, every rescue binding
# the same name. Whether an ordinary write also reaches the name is one
# answer for all of its arms: asked at every arm, each over every binding of
# the name and checking each binding against every arm, the class structure
# phase was cubic in n (800 arms took seconds, 1600 twenty).
n=${1:-200}
i=0
while [ "$i" -lt "$n" ]; do
  printf 'x = begin; %d; rescue => e; 0; end\nputs x\n' "$i"
  i=$((i + 1))
done
