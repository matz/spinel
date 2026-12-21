module Feature
  def read = :included
end
class Parent
  def read = :old
end
class Child < Parent
  include Feature
  def read = :child
end

child = Child.new
top = child.method(:read)
unbound = Child.instance_method(:read)
middle = top.super_method
p middle.call, middle.owner, unbound.super_method.bind_call(child)
p middle.super_method.call

class Parent
  def read = :new
end
p top.super_method.call, unbound.super_method.bind_call(child)
p middle.super_method.call
