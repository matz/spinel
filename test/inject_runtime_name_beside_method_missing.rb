# An operator known at run time that names a method, not an operator, in a program
# with a method_missing: an Array's elements are sent it, an object gets it as written.
class Proxy
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
class T
  def initialize(o) = @o = o
  def go(a) = a.inject(@o)
  def go2(a) = a.inject(10, @o)
end
p T.new("gcd").go([12, 18])
p T.new("gcd").go2([20, 30])
p Proxy.new.foo
def red(t, op) = t.reduce(op)
def red2(t, op) = t.reduce(6, op)
p red([12, 18], :gcd), red2([12, 18], :gcd), red([1, 2], :+), red(Proxy.new, :gcd), red2(Proxy.new, :lcm)
p red([[1], [2]], :concat), red([3, 4], "lcm"), red(1..4, :*), red2({ 1 => 2 }.values, :gcd)
