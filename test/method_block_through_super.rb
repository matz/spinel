# `&method(:m)` handed to a method that passes its block on with super
def mt(x) = [:mt, x]
class H
  def mt(x) = [:h, x]
end
class A
  def me(a) = yield(a)
  def kept(a, &b) = b.call(a)
  def self.cm(a) = yield(a)
end
module M
  def me(a) = super
end
class B < A
  def me(a) = super
  def kept(a, &b) = super
  def self.cm(a) = super
end
class C < B
  def me(a) = super(a)
  def kept(a, &b) = super(a, &b)
end
class D < A
  include M
end
class E < A
  def me(a) = [yield(a), super]
end
p B.new.me("s", &method(:mt))
p C.new.me([1], &method(:mt))
p D.new.me(:sym, &method(:mt))
p E.new.me(1.5, &method(:mt))
p B.new.kept("k", &method(:mt))
p C.new.kept("k", &method(:mt))
p B.cm("c", &method(:mt))
p B.new.me("o", &H.new.method(:mt))
m = method(:mt)
p B.new.me("v", &m), B.new.me(2, &m)
p B.new.me("lit") { |x| [x] }
