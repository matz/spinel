# spinel: int64
# An Integer that may be nil stays nil in a Bignum parameter and its default.
class A
  attr_accessor :v
  def initialize(v = 1) = @v = v
  def f(x) = x
  def g(x: 0) = x
  def h(n, x = n) = x
  def r(*a, x) = x
end
def may(i) = i > 0 ? i : nil
big = 2**70
a = A.new
n = may(0)
p a.f(big), a.f(n), a.send(:f, n), a.method(:f).call(n)
p a.g(x: big), a.g(x: n), a.h(1, big), a.h(n), a.r(big), a.r(1, n)
p A.new(big).v, A.new(n).v, A.new(may(2)).v
a.v = big; a.v = n; p a.v
