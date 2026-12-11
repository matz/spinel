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

# A temporary a `break` leaves the loop past keeps its root: a frame slot
# is cleared only where its scope closes, which the jump passes.
class Acc
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = Acc.new(@n + o.n)
end
def grow(k)
  x = Acc.new(1)
  i = 0
  while true
    x += (x = Acc.new(i))
    break if i >= k
    i += 1
  end
  x.n
end
p grow(5)
def scan(lim)
  t = 0
  (0...12).each do |i|
    next if i == 3
    t += pick(i).v
    break if t > lim
  end
  t
end
p scan(20)
