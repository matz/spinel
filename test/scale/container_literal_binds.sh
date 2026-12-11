#!/bin/sh
# N methods hand one ivar's Array rows to N block calls, each binding its
# own method's parameter: the literals the rows may be are walked once, not
# again after each parameter type a binding sets.
n=${1:-200}
cat <<'RUBY'
MK = [[1], ["a"]]
class T
  def initialize
    @rows = [[0, 1], ["a"]]
  end
RUBY
i=0
while [ "$i" -lt "$n" ]; do
  echo "  def set$i(v) = @rows = v"
  echo "  def use$i = @rows.each { |r| sink$i(r) }"
  i=$((i + 1))
done
echo "end"
i=0
while [ "$i" -lt "$n" ]; do
  printf 'def sink%d(x)\n  x << :s\n  x.size\nend\n' "$i"
  i=$((i + 1))
done
echo "t = T.new"
i=0
while [ "$i" -lt "$n" ]; do
  echo "t.set$i(MK)"
  echo "t.use$i"
  i=$((i + 1))
done
echo "p 1"
