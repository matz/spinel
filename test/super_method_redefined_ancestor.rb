# A previous definition of the same owner is never its own parent.
class Base
  def read = 9
end
class Parent < Base
end
class Child < Parent
  def read = 0
end
top = Child.new.method(:read)
base = top.super_method
class Parent
  def read = 1
end
first = top.super_method
class Parent
  def read = 2
end
p base.call, base.super_method.nil?
p first.call, first.super_method.call
p top.super_method.call, top.super_method.super_method.call
