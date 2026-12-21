# Reading a class receiver through a versioned capture must still
# distinguish a bound method from a copy with its receiver dropped.
class Parent
  def self.read = :first
end
class Child < Parent
  def self.read = :child
end
saved = Child.method(:read)
p saved.super_method.call
class Parent
  def self.read = :second
end
p saved.super_method.call, saved.receiver
begin
  p Child.method(:read).unbind.receiver
rescue NoMethodError => e
  p e.name, e.args, e.receiver.class
end
begin
  copy = Child.method(:read).unbind
  p copy.receiver
rescue NoMethodError => e
  p e.name, e.receiver.class
end
