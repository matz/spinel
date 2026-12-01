# Method#super_method where the method behind is a builtin's answers the
# builtin's Method, bound to the same receiver: call, owner, name, arity,
# parameters, inspect, to_proc, its own super_method (nil), and a Method
# held in a local.
class SafeBuffer < String
  def concat(value) = super(value.upcase)
  def safe_concat(value) = method(:concat).super_method.call(value)
end
b = SafeBuffer.new("<p>")
b.safe_concat("x")
b.concat("y")
puts b
sm = b.method(:concat).super_method
p sm.owner, sm.name, sm.arity
p sm.parameters
p sm.receiver.equal?(b)
p sm.super_method
sm.call("z")
puts b
pr = b.method(:concat).super_method.to_proc
pr.call("w")
puts b
p sm.inspect
class K
  def to_s = "K!"
  def inspect = "KI"
end
k = K.new
t = k.method(:to_s).super_method
p t.owner, t.name, t.arity
p t.call.start_with?("#<K")
p k.method(:inspect).super_method.owner
lm = b.method(:concat)
p lm.super_method.owner
