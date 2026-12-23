class Base
  def read = 1
end
class Child < Base
  def read = 2
  def check
    parent = method(:read).super_method
    p parent.owner, parent.unbind.bind(self).call
    p parent.super_method&.call
  end
end
class Leaf < Child
  def read = 3
end

Child.new.check
Leaf.new.check

def parent_of(m) = m.super_method
p parent_of(Leaf.new.method(:read)).call
