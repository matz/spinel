# A Kernel function called with a splat, where a class has a method of the name or the method's block is handed on
class B
  def raise(*a) = Kernel.raise(*a)
  def exit(*a) = Kernel.exit(*a)
  def sleep(*a) = Kernel.sleep(*a)
  def throw(*a) = Kernel.throw(*a)
  def rand(*a) = Kernel.rand(*a)
  def t(n)
    yield
  rescue Exception => e
    p n, e.class, e.message
  end
  def go
    t(1) { raise "x" }
    t(2) { raise ArgumentError, "own" }
    t(3) { raise IOError }
    t(4) { raise 3 }
    t(5) { exit }
    t(6) { exit 4 }
    t(7) { exit false }
    t(8) { exit 1, 2 }
    t(9) { p sleep(0) }
    t(10) { p sleep(-1) }
    t(11) { p(catch(:k) { throw :k, 5 }) }
    t(12) { throw :none }
    t(13) { p rand(1) }
    t(15) { raise 1, 2, 3, 4 }
  end
end
B.new.go
class D
  def g(*a) = raise(*a)
  def e(*a) = exit(*a)
end
def t(n)
  yield
rescue Exception => e
  p n, e.class, e.message
end
t(20) { D.new.g("d") }
t(21) { D.new.e(3) }
a = ["m"]
t(22) { raise(*a) }
class E < B
  def h(*a) = raise(*a)
end
t(23) { E.new.h(IOError, "sub") }
