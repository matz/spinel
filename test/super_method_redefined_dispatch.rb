class Base
  def read = [__method__, __callee__, 1]
end
class Child < Base
  def read = 2
  def parent = method(:read).super_method
end
class Leaf < Child
  def read = 3
end

class Base
  alias saved read
end
first = Child.new.parent
class Base
  def read = 4
end
p first.name, first.call, Child.new.method(:saved).call
p Leaf.new.parent.call, Child.new.parent.call

m = Child.new.method(:read)
while m
  p m.call
  m = m.super_method
end

value = Child.new
value = 1 if ARGV.size > 99
p value.method(:read).super_method.call
