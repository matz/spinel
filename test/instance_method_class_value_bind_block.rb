# bind on an UnboundMethod a class held in a variable made, of a method that
# takes a block (a forwarder's `&b`, as DelegateClass makes them): the capture
# holds the method's proc form, which the bind finds and calls with the block.
class A
  def twice(n) = yield(n) * 2
  def fwd(*a, **kw, &b) = twice(*a, **kw, &b)
end
class B < A; end
@klass = A
@obj = @klass.new
p @klass.instance_method(:twice).bind(@obj).call(3) { |v| v + 1 }
p @klass.instance_method(:fwd).bind(B.new).call(4) { |v| v * 10 }
