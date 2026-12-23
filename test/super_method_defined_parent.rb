class Parent
  def read(x) = x + 1
  define_singleton_method(:read) { 3 }
end
class Child < Parent
  def read(x) = x
  def self.read = 0
end

child = Child.new
top = child.method(:read)
old = top.super_method
unbound = Child.instance_method(:read).super_method
singleton = Child.method(:read).super_method
class Parent
  define_method(:read) { |x| x + 2 }
  define_singleton_method(:read) { 4 }
end

p old.call(10), top.super_method.call(10)
p unbound.bind_call(child, 20), Child.instance_method(:read).super_method.bind_call(child, 20)
p singleton.call, Child.method(:read).super_method.call
