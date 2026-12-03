# A BasicObject subclass that includes Kernel answers Kernel's methods on a
# receiver of its own class (not boxed), and so does its subclass;
# respond_to? asks the class's methods, then respond_to_missing?. A module
# that includes Kernel brings it in too.
class WithKernel < BasicObject
  include ::Kernel
  def foo = 1
  def respond_to_missing?(m, priv = false) = m == :bar
end
class BelowKernel < WithKernel
  def baz = 2
end
module KernelInside
  include ::Kernel
end
class ThroughModule < BasicObject
  include ::KernelInside
end
k = WithKernel.new
s = BelowKernel.new
p k.nil?, k.frozen?, k.class, s.class
p k.respond_to?(:foo), k.respond_to?(:bar), k.respond_to?(:nope)
p s.respond_to?(:foo), s.respond_to?(:baz), s.respond_to?(:bar), s.respond_to?(:nope)
p s.is_a?(::Kernel), s.instance_variables
m = ThroughModule.new
p m.nil?, m.class, m.respond_to?(:nil?)
