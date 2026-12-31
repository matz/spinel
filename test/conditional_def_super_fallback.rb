class Base
  def m = "base"
end

class Parent < Base
end

class Child < Parent
  def m = "child+" + super
end

x = Parent.new
y = Child.new
p x.m, y.m
p x.respond_to?(:m), Parent.method_defined?(:m)
p Parent.instance_methods.include?(:m), Parent.instance_methods(false).include?(:m)

if ARGV.empty?
  class Parent
    def m = "parent"
  end
end
p x.m, y.m
p x.respond_to?(:m), Parent.method_defined?(:m)
p Parent.instance_methods.include?(:m), Parent.instance_methods(false).include?(:m)
