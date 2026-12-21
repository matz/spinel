# The override is captured once. Each super_method reads the parent's
# current definition, and each result keeps the definition it found.
class Parent
  def read(x) = x + 1
end
class Child < Parent
  def read(x) = 0
end

child = Child.new
top = child.method(:read)
first = top.super_method
unbound = Child.instance_method(:read).super_method
class Parent
  def read(x) = x + 2
end
second = top.super_method
p first.call(10), second.call(10), first == second
p first.owner, first.name, first.receiver == child
p unbound.bind_call(child, 20), Child.instance_method(:read).super_method.bind_call(child, 20)
p first.unbind == unbound, second == [top].first.super_method
