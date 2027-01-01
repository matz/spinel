# Ordinary lookup starts on Parent. Child's super starts just past Child.
# Both see the same version, but a miss raises a different error.
class Parent
end

class Child < Parent
  def m = "child+" + super
end

x = Parent.new
y = Child.new
p (x.m rescue $!.message), (y.m rescue $!.message)
p x.respond_to?(:m), Parent.method_defined?(:m), Parent.instance_methods(false).include?(:m)

if ARGV.empty?
  class Parent
    def m = "parent"
  end
end

p (x.m rescue $!.message), (y.m rescue $!.message)
p x.respond_to?(:m), Parent.method_defined?(:m), Parent.instance_methods(false).include?(:m)
