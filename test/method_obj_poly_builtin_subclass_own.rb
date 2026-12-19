# A Method of a builtin subclass's own method, captured on a value that may
# hold another type, reads its class's method: inspect, owner, arity and
# parameters are the subclass's, not the builtin's.
class SafeBuffer < String
  def concat(value) = super(value.upcase)
end

class Bag < Array
  def push(x, y = 0) = super(x + y)
end

class Plain < String
end

y = SafeBuffer.new("a")
y = 1 if ARGV.size > 99
p y.method(:concat)
p y.method(:concat).owner
p y.method(:concat).arity
p y.method(:concat).parameters
p y.method(:concat).call("b")
p SafeBuffer.new("s").method(:concat)

b = Bag.new
b = "s" if ARGV.size > 99
p b.method(:push)
p b.method(:push).owner
p b.method(:push).arity
p b.method(:push).call(1, 2)

q = Plain.new("p")
q = 1 if ARGV.size > 99
p q.method(:concat).owner
p q.method(:concat).arity
