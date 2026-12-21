# Both names get a new definition. The alias keeps the original body
# with its own local slots, and parent lookup still sees the original.
class Parent
  def read(value)
    result = value + 1
    result
  end
  alias saved read
end
class Child < Parent
  def read(value) = 0
end

saved = Parent.new.method(:saved)
child = Child.new.method(:read)
p saved.call(10), child.super_method.call(20)
class Parent
  def read(value) = value + 2
  def saved(value) = 0
end
p saved.call(30), child.super_method.call(40)
