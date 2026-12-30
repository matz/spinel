# A class with a method_missing that answers to_a, and no to_a of its own: each
# place that converts with to_a asks it (a splat, Queue.new, Array(), a call, a
# send, a Method, &:to_a), and the splat of a method's own rest asks nothing.
class G
  def initialize(n) = @n = n
  def method_missing(name, *args) = name == :to_a ? [@n, @n + 1] : super
  def respond_to_missing?(name, priv = false) = name == :to_a
end
gs = [G.new(1), G.new(5)]
p gs.map(&:to_a)
p gs.map { |g| g.send(:to_a) }
p gs.map { |g| g.public_send(["to", "a"].join("_")) }
p gs[0].method(:to_a).call
def two(a, b) = [b, a]
p two(*gs[1])
x = [gs[0], [7], nil, 3]
x.each { |v| p [*v] }
p gs.flat_map(&:to_a)
def pass(*args) = [*args]
p pass(gs[0], 2).size
q = Queue.new(gs[0])
p q.size
p Array(gs[1])
