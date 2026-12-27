#!/bin/sh
# N classes that each forward a call to a builtin's method of the same name,
# as `def size(...) = items.size(...)`. The counts and channels the callers
# pass must come from the calls of the name, and a call's def from the kept
# parents, in place of a walk of the program for each forwarder and call.
n=${1:-50}
i=0
while [ "$i" -lt "$n" ]; do
  echo "class C$i"
  echo "  def size(...) = items.size(...)"
  echo "  def items = [$i]"
  echo "end"
  i=$((i + 1))
done
echo "p C0.new.size"
