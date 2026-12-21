# The subclass makes the capture polymorphic. The current receiver still
# holds Child's first definition, whose parent is Base's method.
class Base
  def read = 1
end
class Child < Base
  def read = 2
  def check = method(:read).super_method.call
end
class Leaf < Child
  def read = 3
end

Leaf.new
p Child.new.check
class Child
  def read = 4
end
