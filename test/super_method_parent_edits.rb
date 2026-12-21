class Base
  def read = 8
end
class Parent < Base
  def read = 1
end
class Child < Parent
  def read = 0
end

child = Child.new
top = child.method(:read)
unbound = Child.instance_method(:read)
saved = top.super_method
class Parent
  remove_method :read
end
p top.super_method.call, unbound.super_method.bind_call(child)
class Parent
  def read = 2
end
p top.super_method.call
class Parent
  undef read
end
p top.super_method, unbound.super_method
class Parent
  def read = 3
end
p saved.call, saved.super_method.call
p top.super_method.call, unbound.super_method.bind_call(child)
