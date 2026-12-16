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

# A `case` arm in a loop ends in its `break`: the arm's slot is cleared
# before it, so the arm still takes a slot. (A receiver that is never nil:
# one a call tests for nil is held inside the call's own expression.)
def fresh(i) = i % 3 == 0 ? Leaf.new(i) : i % 3 == 1 ? Twig.new(i) : Node.new(i)
def tally(n)
  out = []
  i = 0
  while i < n
    case i % 3
    when 0 then out << fresh(i).label
    when 1 then out << fresh(i).label + "!"
    else out << fresh(i).v.to_s
    end
    i += 1
  end
  out
end
puts tally(9)

# Outside a loop a root takes no slot the frame lacks: the frame is
# zeroed on every call, where the root is pushed only when the branch runs.
class Node
  def nx = $nodes[(@v + 1) % 12]
end
def cold(i, a)
  if i < 0
    a << pick(-i).nx.nx.nx.label
    a << pick(1 - i).nx.nx.nx.label
  end
  a.size + i
end
p (0...5).sum { |i| cold(i, []) } + cold(-2, [])

# Nor does a loop under such a branch: the frame's zeroing is paid on
# every call, the loop's passes only on the calls that take the branch.
def cold_loop(i, a)
  if i < 0
    k = 0
    while k < 2
      a << pick(k - i).nx.nx.label
      k += 1
    end
  end
  a.size + i
end
p (0...5).sum { |i| cold_loop(i, []) } + cold_loop(-2, [])

# Nor a loop in an arm of a conditional expression: it too runs only on
# the calls that take the arm.
def tern_loop(i, a)
  n = i < 0 ? 2.times { |k| a << pick(k - i).nx.nx.label } : 0
  a.size + i + n
end
p (0...5).sum { |i| tern_loop(i, []) } + tern_loop(-2, [])

# A raise leaves a rescued body by a longjmp from any call in it, past
# where a slot would be cleared: there a root stays a root, which the
# landing drops (a slot would keep the object through the rescue body).
def guarded(n)
  out = [pick(n).nx.label]
  begin
    k = 0
    while k < n
      raise "stop #{k}" if k == 4
      out << Maker.new(k).build(2)
      k += 1
    end
  rescue => e
    out << e.message
  end
  out << pick(n + 1).nx.label
  out.join(",")
end
puts guarded(6)
