# An UnboundMethod no site binds or defines a method of has no wrapper to
# build: Kernel#method of any name made one arm, and a wrapper, per method
# the program defines. The value still answers what it is, and a capture
# a site does bind is still called.
class Renderable
  KERNEL_METHOD = Kernel.instance_method(:method)
  private_constant :KERNEL_METHOD
  def self.km = KERNEL_METHOD
  def initialize(x) = @x = x
  def show = "R(#{@x})"
end

class Pair
  def hi(n) = "hi #{n}"
end

km = Renderable.km
p km.class
p km.name
p km.arity
p Renderable.new(1).show
p Kernel.instance_method(:class).bind_call(Pair.new)
fr = Kernel.instance_method(:frozen?)
p fr.bind_call([])
p Pair.new.hi(2)

# ...and one a send binds, by name or by a name only the run time knows
fz = Kernel.instance_method(:frozen?)
p fz.send(:bind_call, [])
sn = ARGV.size > 99 ? :itself : :bind_call
p fz.public_send(sn, :a)
fn = Kernel.instance_method(:frozen?)
p fn.send(:send, :bind_call, [])

# A send of a run-time name to a value of another type binds none: a
# delegator's forwarding is asked again once its target is typed
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *args, &blk) = @t.__send__(m, *args, &blk)
  def respond_to_missing?(m, priv = false) = true
end
p Fwd.new(Pair.new).hi(3)
