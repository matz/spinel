class Root
  def read = yield(:root)
end
class Parent < Root
  def read = yield(:parent)
  def capture = method(:read)
end
class Child < Parent
  def read = yield(:child)
end

parent = Parent.new
child = Child.new
saved = parent.capture
p saved.call { |v| v }, child.capture.super_method.call { |v| v }

class Parent
  def read = yield(:new)
end
p saved.call { |v| v }, parent.capture.call { |v| v }
p child.capture.super_method.call { |v| v }
