# define_method with an UnboundMethod of Kernel or Object defines a method
# that runs the builtin on the receiver.
module Probe
  define_method(:plain_is_a?, Kernel.instance_method(:is_a?))
  define_method(:plain_format, Kernel.instance_method(:format))
  define_method(:plain_p, Kernel.instance_method(:p))
  define_method(:plain_class, Object.instance_method(:class))
end

class Thing
  include Probe
end

class Other
  define_method(:kind, Kernel.instance_method(:class))
  define_method(:frozen_now?, Kernel.instance_method(:frozen?))
  define_method(:kind_s, Kernel.instance_method("class"))
  define_method("plain_itself", Object.instance_method("itself"))
end

t = Thing.new
p t.plain_is_a?(Probe)
p t.plain_is_a?(String)
p t.plain_format("%d", 1)
p t.plain_format("%d-%d", 1, 2)
p t.plain_format("%<a>s", a: "kw")
p t.plain_p
p t.plain_p(3, 4)
p t.plain_class
o = Other.new
p o.kind
p o.frozen_now?
p o.kind_s
p o.plain_itself.equal?(o)
p o.freeze.frozen_now?

class P
  def to_s = "P!"
end
class A < P
  define_method(:ks, Kernel.instance_method(:class))
end
p A.new.ks
