# The class-level instance variables of a reopened builtin class are listed,
# read and set through reflection as any class's are.
class String
  @s = 1
  @b = "x"
end
class Array
  @a = 2
end
class Integer
  @i = nil
end
k = "x".class
ks = [String, Array, Integer, Float, "".class, [].class, 1.class]
p String.instance_variables, k.instance_variables, ks.map(&:instance_variables)
p ks.map { |c| c.instance_variable_get(:@s) }, ks.map { |c| c.instance_variable_defined?(:@a) }
k.instance_variable_set(:@s, 5)
k.instance_variable_set(:@n, 6)
p String.instance_variable_get(:@s), k.instance_variables, String.instance_variables
class String
  def self.s = @s
  p @s, @n, instance_variables
end
p String.s

class Object
  @o = 1
  def self.oo = @o
end
class BasicObject
  @bo = 5
end
module Kernel
  @kk = 6
end
class Foo
  @f = 1
end
@m = 2
@o = 9
p Object.instance_variables, instance_variables, Object.instance_variable_get(:@o), Object.oo, @o
p BasicObject.instance_variables, Kernel.instance_variables, Foo.instance_variables, Object.new.instance_variables
[Object, Foo, Kernel, self].each { |k| p k.instance_variables, k.instance_variable_get(:@o) }
