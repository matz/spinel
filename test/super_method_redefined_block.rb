# The name alone would pick the last definition's block wrapper.
class Parent
  def read = yield(1)
end
class Child < Parent
  def read = yield(0)
end

child = Child.new
first = Child.instance_method(:read).super_method
class Parent
  def read = yield(2)
end
p first.bind_call(child) { |x| x + 3 }
p Child.instance_method(:read).super_method.bind_call(child) { |x| x + 3 }
