#!/bin/sh
# N methods that each run five blocks on a class only the run knows
# (`k.class_eval { }`). For each such call the compiler asks whether the
# program defines a class_eval of its own: that reads the program's defs, not
# every node.
n=${1:-100}
echo "class K; def self.tag = :k; end"
echo "class L; def self.tag = :l; end"
i=0
while [ "$i" -lt "$n" ]; do
  echo "def ev$i(k)"
  for j in 1 2 3 4 5; do echo "  k.class_eval { [tag, $i + $j] }"; done
  echo "end"
  i=$((i + 1))
done
i=0
while [ "$i" -lt "$n" ]; do
  echo "p ev$i([K, L][$i % 2])"
  i=$((i + 1))
done
