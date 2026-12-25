#!/bin/sh
# One class with a definer of a computed name that nothing calls and N methods
# made twice, each called in the class body after each version. Such a definer
# makes each call one that may define, and the record asks each again without
# it (lr_opaque_unread), by the def the call finds.
n=${1:-50}
echo "class A"
echo "  def self.make(name, &body) = define_method(name, &body)"
i=0
while [ "$i" -lt "$n" ]; do
  echo "  def m$i = 1"
  echo "  def self.t$i = new.m$i"
  echo "  t$i"
  echo "  def m$i = 2"
  echo "  t$i"
  i=$((i + 1))
done
echo "end"
echo "p A.t0"
