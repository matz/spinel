#!/bin/sh
# K methods on Object, each called from its own reopening of Array
# (desugar_object_method_builtin_overrides). The reopenings' defs are indexed
# once; a walk of the program per Object def and per reopening is cubic.
n=${1:-200}
echo 'class Object'
i=0
while [ "$i" -lt "$n" ]; do
  echo "  def cm$i(a, &b) = [a, [1].map(&b)]"
  i=$((i + 1))
done
echo 'end'
i=0
while [ "$i" -lt "$n" ]; do
  echo 'class Array'
  echo "  def go$i = cm$i(1) { 41 }"
  echo 'end'
  echo "p [].go$i"
  i=$((i + 1))
done
