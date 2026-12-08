# send and public_send with a literal name on an object of a BasicObject
# subclass that includes Kernel, and Object's methods on such an object
# after `def e.single` gave it a singleton class.
# (Kernel under a condition the run decides comes through a module of the
# program: an include of Kernel itself there is refused at compile time)
module KernelMix
  include ::Kernel
end
class E < BasicObject
  include ::Kernel
  def initialize(v) = @v = v
  def plain = @v
end
class B < BasicObject
  def initialize(v) = @v = v
  def plain = @v
end
def try(t)
  r = yield
  ::Kernel.puts "#{t}: #{r.inspect}"
rescue ::NoMethodError => e
  ::Kernel.puts "#{t}: #{e.class}"
end
e = E.new(4)
def e.single = @v + 1
try(:class) { e.class }
try(:single) { e.single }
try(:send) { e.send(:single) }
try(:public_send) { e.public_send(:single) }
try(:send_plain) { e.send(:plain) }
try(:frozen) { e.frozen? }
try(:nil) { e.nil? }
try(:kind) { [e.kind_of?(E), e.is_a?(::Kernel), e.instance_of?(E)] }
g = E.new(7)
try(:no_single_send) { g.send(:plain) }
try(:no_single_public) { g.public_send(:plain) }
b = B.new(1)
try(:bare_send) { b.send(:plain) }
try(:bare_public) { b.public_send(:plain) }
try(:bare_under) { b.__send__(:plain) }
# A class whose include of Kernel is skipped at run time has no send.
class D < BasicObject
  include ::KernelMix if ::ARGV.size > 0
  def initialize(v) = @v = v
  def plain = @v
end
d = D.new(3)
try(:cond_send) { d.send(:plain) }
try(:cond_public) { d.public_send(:plain) }
try(:cond_under) { d.__send__(:plain) }
