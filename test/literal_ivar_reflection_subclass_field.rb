# instance_variable_get / instance_variable_defined? with a literal name, in
# a method the superclass defines, read a field only a subclass declares:
# the one the subclass's own `@x =` wrote, or the one a computed
# instance_variable_set in the superclass stored the value in.

class Base
  def put(name, value) = instance_variable_set(name, value)
  def read_x = instance_variable_get(:@x)
  def x_defined? = instance_variable_defined?(:@x)
  def read_y = instance_variable_get("@y")
  def y_defined? = instance_variable_defined?("@y")
end

class Child < Base
  def x = @x
end

class Other < Base
  def initialize = @y = "set by Other"
  def y = @y
end

c = Child.new
p c.read_x, c.x_defined?
c.put("@x", 2)
p c.read_x, c.x_defined?, c.x

o = Other.new
p o.read_y, o.y_defined?, o.y
p o.read_x, o.x_defined?

b = Base.new
p b.read_x, b.x_defined?
b.put("@x", 3)
p b.read_x, b.x_defined?
