# A send by a run-time name that passes a block on reaches an attribute's
# writer, which takes no block. A `def name=` that takes one is given it.
class Row
  attr_accessor :size
  def grow=(v, &b)
    @size = b ? b.call(v) : v
  end
end
class Other
  def hi = 1
end
Pair = Struct.new(:left, :right)
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk) = @t.public_send(name, *args, &blk)
  def respond_to_missing?(n, p = false) = true
end
r = Row.new
g = Fwd.new(r)
g.size = 9
p r.size, g.size
t = [Other.new, r][ARGV.size + 1]
n = ARGV.empty? ? :size= : :hi
args = [10]
p t.public_send(n, *args) { 1 }
p r.size
p r.public_send(n, *args, &nil)
r.public_send(n, 11) { 2 }
p r.size
m = ARGV.empty? ? :grow= : :hi
t.public_send(m, 4) { |v| v * 3 }
p r.size
pair = Pair.new(1, 2)
h = Fwd.new(pair)
h.left = 7
p pair.left, h.right
bad = ARGV.empty? ? 7 : nil
begin
  t.public_send(n, 13, &bad)
rescue TypeError => e
  puts e.message
end
p r.size
