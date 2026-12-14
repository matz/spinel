# A nil handed to a method that a subclass overrides reaches the override's
# parameter too: the call dispatches over the subclasses, an arm per override.
class A
  def g(x = 1) = x
  def h = g(nil)
  def k(x: 1) = x
end
class B < A
  def g(x = 2) = [x]
  def k(x: 2) = [x]
end
class C < B
end

def mk(i) = i == 0 ? A.new : B.new

p A.new.g(nil)
p B.new.g
p C.new.g
p B.new.g(5)
[0, 1].each { |i| p mk(i).g(nil) }
p A.new.h
p B.new.h
p A.new.k(x: nil)
p B.new.k

module M
  def f(x = 1.5) = x
end
class D
  include M
end
class E < D
  def f(x = 2.5) = [x]
end
p D.new.f(nil)
p E.new.f
