# The method lists and instance_method on a value that holds nil or a
# class (a local a block writes): a Class value answers as CRuby does, and
# any other value raises NoMethodError.
class Base
  def base_pub = 1
  protected def base_prot = 2
end

module Greet
  def hello = 3
end

c = nil
p((c.instance_methods rescue $!.message))
p((c.instance_method(:z) rescue $!.message))

[1].each do
  c = Class.new(Base) do
    include Greet
    def z = 1
    private def y = 2
  end
end
p c.instance_methods.first(3)
p c.public_instance_methods(false)
p c.private_instance_methods(false)
p c.protected_instance_methods
p c.private_instance_methods.first(1)
p c.instance_methods(true).include?(:hello)
p c.method_defined?(:z), c.private_method_defined?(:y)
u = c.instance_method(:z)
p u.name, u.owner == c, u.arity
p c.instance_method(:base_pub).owner
p((c.instance_method(:nope) rescue $!.class))

m = nil
[1].each do
  m = Module.new do
    include Greet
    def mz = 1
    private def my = 2
  end
end
p m.instance_methods.sort
p m.private_instance_methods(false)
p m.instance_method(:mz).name

k = nil
[Base, Greet].each { |x| k = x if x.name == "Base" }
p k.instance_methods(false), k.protected_instance_methods(false)
k = 5 if c
p((k.instance_methods rescue $!.class))

# a Class.new with no superclass, written in a block
c2 = nil
[1].each { c2 = Class.new { def z = 1; private def y = 2 } }
p c2.instance_methods(false), c2.private_instance_methods(false), c2.instance_methods.include?(:z)
