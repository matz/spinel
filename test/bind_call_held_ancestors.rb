class Root
  def f(x) = :root
end
class Base < Root
  def f(x) = :base
  def captured = [method(:f).super_method.unbind].first
end
class Child < Base
  def f(x) = :child
end
p Child.new.captured.bind_call(Child.new, "x")

class B
  def foo(x) = x
end
class C < B
  def foo(x) = x + 1
end
u = [C.instance_method(:foo)][0]
s = u.super_method
p s.bind_call(C.new, 1)
