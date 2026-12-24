# A Method of a class method captured on a Class value whose class is known
# only at run time: a value a block yields, or one an Array holds. The
# Method renders, counts and lists as the class method does, and its
# super_method is the superclass's class method.
class Root
  def self.read(a, b = 1) = "Root #{a}"
end

class Parent < Root
  def self.read(x) = "Parent #{x}"
end

class Kid < Parent
end

def pass(k) = yield(k)

[Parent, Kid, Root].each do |k|
  m = [pass(k) { |v| v }.method(:read)].first
  p m
  p m.arity
  p m.parameters
  p m.name
  p m.receiver
  p m.call(1)
  s = m.super_method
  p s
  p s&.call(2)
end

[Parent, Kid, Root].each do |k|
  m = [k.method(:read)].first
  p m
  p m.arity
  p m.receiver
  p m.call(3)
  s = m.super_method
  p s
  p s&.arity
  p s&.call(4)
end

p [pass(Parent) { |v| v }.method(:read)].first.super_method.call(5)
