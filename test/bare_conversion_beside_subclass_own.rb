# A bare Integer(x), Float(x) or Array(x) in a method, where a subclass defines a method of that name: a call on an
# instance of the subclass runs its method, and one on another object Kernel's.
class C
  def i(x) = Integer(x)
  def ib(x) = Integer(x, 16)
  def ie(x) = Integer(x, exception: false)
  def f(x) = Float(x)
  def r(x) = Rational(x)
  def c(x) = Complex(x)
  def h(x) = Hash(x)
  def a(x) = Array(x)
  def s(x) = String(x)
  def m(a) = a.map { |x| Integer(x) }
end
class D < C
  def Integer(x, b = 10, exception: true) = [:int, x, b, exception]
  def Float(x) = [:float, x]
  def Rational(x) = [:rat, x]
  def Complex(x) = [:cpx, x]
  def Hash(x) = [:hash, x]
  def Array(x) = [:arr, x]
  def String(x) = [:str, x]
end
class E < D
  def Integer(x, b = 1, exception: true) = "E#{x}"
end
class F < C
end
[C, D, E, F].each do |k|
  o = k.new
  p o.i("7"), o.ib("ff"), o.ie("x"), o.f("2.5"), o.r("1/2"), o.c("1+2i"), o.h([]), o.a(3), o.s(:q), o.m(["1", "2"])
end
