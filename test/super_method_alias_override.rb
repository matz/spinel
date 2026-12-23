# An escaped Method can share a parent lookup with a subclass override.
class Base
  def read = yield(:base)
end
class Parent < Base
  def read = yield(:first)
  alias saved read
  def capture = method(:saved)
end
class Child < Parent
  def read = yield(:child)
end

parent = Parent.new
Child.new
m = parent.capture
p m == parent.method(:read), m.super_method.call { |x| x }
class Parent
  def read = yield(:second)
end
p m == parent.method(:read), m.super_method.call { |x| x }
