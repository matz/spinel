# spinel: gc-stress
# A receiver held in a temporary inside a loop or a block -- a call's
# answer or a fresh object -- stays alive while its method allocates and
# reads it again, whichever class's method the call runs.

class Node
  def initialize(v) = @v = v
  attr_reader :v
  def label = "n#{@v}" + "-" * (@v % 3) + @v.to_s
end
class Leaf < Node
  def label = "leaf:" + super + ":" + @v.to_s
end
class Twig < Node
  def v = @v + 1
end
$nodes = (0...12).map { |i| [Leaf, Twig, Node][i % 3].new(i) }
#: (Integer) -> Node
def pick(i) = $nodes[i]

class Maker
  def initialize(i) = @parts = [i, i * 2]
  def build(n) = (0...n).map { |k| "#{@parts[0]}.#{k}" }.join(",") + "|" + @parts.sum.to_s
end

sum = 0
labels = []
i = 0
while i < 12
  sum += pick(i).v
  labels << pick(i).label
  labels << Maker.new(i).build(3) if i.even?
  i += 1
end
p sum
puts labels

3.times do |r|
  [4, 7].each { |k| puts Maker.new(k + r).build(2), pick(k + r).label }
end
