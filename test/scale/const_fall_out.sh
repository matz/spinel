#!/bin/sh
# N methods that each read a constant written under a condition in an inner
# module, where the outer module has one of the name. Each read is rewritten
# to take whichever is set: the reads are all asked before the first rewrite,
# so the load record is rebuilt once, not for each read.
n=${1:-100}
echo "module A"
echo "  T = 1"
echo "  module B"
echo "    T = 2 if ARGV.size > 5"
i=0
while [ "$i" -lt "$n" ]; do
  echo "    def self.f$i = T"
  echo "    p f$i"
  i=$((i + 1))
done
echo "  end"
echo "end"
