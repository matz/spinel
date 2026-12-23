class Parent
  def read = 1
  def read=(x)
    :old
  end
end
class Child < Parent
  def read = 0
  def read=(x)
    :child
  end
end

child = Child.new
reader = child.method(:read)
writer = Child.instance_method(:read=)
first = reader.super_method
old = writer.super_method
class Parent
  attr_accessor :read
end

p reader.super_method.call
p writer.super_method.bind_call(child, 42)
p reader.super_method.call
p old.bind_call(child, 99), first.call
class Parent
  def read = 3
end
p reader.super_method.call
