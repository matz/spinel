#!/bin/sh
# N classes, 40 methods that another class defines twice, and 40 methods that
# each ask a class only the run knows for a name only the run knows
# (`k.method_defined?(m)`). The presence survey asks, for each of these
# readers and each method with versions, which classes hold a version: that
# is one answer for the name, not a walk of every class per reader.
n=${1:-200}
i=0
while [ "$i" -lt "$n" ]; do echo "class K$i; def own$i = $i; end"; i=$((i + 1)); done
echo "class V"
i=0
while [ "$i" -lt 40 ]; do echo "  def m$i = $i"; i=$((i + 1)); done
echo "end"
echo "p V.new.m0"
echo "class V"
i=0
while [ "$i" -lt 40 ]; do echo "  def m$i = $i + 1"; i=$((i + 1)); done
echo "end"
i=0
while [ "$i" -lt 40 ]; do echo "def ask$i(k, m) = k.method_defined?(m)"; i=$((i + 1)); done
echo "ks = [K0, K1, V]"
echo "ms = %w[m1 own1 none].map(&:to_sym)"
i=0
while [ "$i" -lt 40 ]; do echo "p ask$i(ks[$i % 3], ms[$i % 3])"; i=$((i + 1)); done
