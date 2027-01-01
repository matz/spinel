#!/bin/sh
# N classes whose initialize takes a block, each made once with a block and
# once without one, beside a yielding `self.new` called N times. Each site
# asks whether its class's `new` is handed an optional block: an answer must
# not walk the program's calls again for each site.
n=${1:-100}
cat <<'RUBY'
class Y
  def self.new(a = 0)
    c = super()
    return c unless block_given?
    yield c
  end
  def v = 1
end
RUBY
i=0
while [ "$i" -lt "$n" ]; do
  echo "class K$i"
  echo "  def initialize(a = 0) = @a = block_given? ? yield(a) : a"
  echo "  def a = @a"
  echo "end"
  echo "p K$i.new($i) { |q| q + 1 }.a + K$i.new($i).a"
  echo "p Y.new($i) { |q| q.v + $i }"
  i=$((i + 1))
done
