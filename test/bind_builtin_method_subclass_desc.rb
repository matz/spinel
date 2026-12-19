# A builtin's UnboundMethod bound to an instance of a subclass renders the
# subclass ahead of the owner, as CRuby's Method#inspect does; bound to the
# builtin's own instance, the owner alone.
class SafeBuffer < String
  def concat(value) = super(value.upcase)
end

class Bag < Array
end

s = SafeBuffer.new("a")
p String.instance_method(:concat).bind(s)
p String.instance_method(:upcase).bind(s)
p String.instance_method(:upcase).bind("x")
p String.instance_method(:concat).bind(s).call("z")

y = SafeBuffer.new("a")
y = 1 if ARGV.size > 99
p String.instance_method(:concat).bind(y)

b = Bag.new
p Array.instance_method(:push).bind(b)
p Array.instance_method(:push).bind([])

w = SafeBuffer.new("w")
w = 1 if ARGV.size > 99
p w.method(:concat).super_method

# a module's method bound renders its owner alone; one CRuby writes in Ruby
# carries its location
p Kernel.instance_method(:frozen?).bind(s)
p Kernel.instance_method(:hash).bind(s)
p s.method(:tap)
p Kernel.instance_method(:then).bind(3)
p Kernel.instance_method(:frozen?).bind(y)
