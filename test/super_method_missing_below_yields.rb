# A super with no method above it runs the method_missing of the object's own class, below the def's, also
# one that yields, and hands it the block.
class Base
  def fetch(k, *r, d: 1, &b) = super
  def self.make(k) = super
  def plain(x) = [super(x + 1), super(x + 2)]
end
class A < Base
  def method_missing(n, *a, **kw)
    return [:a, n, a, kw] unless block_given?
    [:a, n, a, kw, yield(a.size)]
  end
  def respond_to_missing?(n, p = false) = true
end
class B < Base
  def method_missing(n, *a, **kw, &b) = [:b, n, a, kw, b&.call(9)]
  def self.method_missing(n, *a) = block_given? ? yield : [:cb, n, a]
end
class C < A; end
class D < A
  def method_missing(n, *a, **kw) = [:d, super]
end
[A, B, C, D].each do |k|
  o = k.new
  p o.fetch(1), o.fetch(1, 2, d: 3), o.fetch(1) { |x| x * 10 }, o.plain(5)
end
p B.make(3)
begin; A.make(3); rescue NoMethodError; puts $!.message; end
begin; Base.new.fetch(1); rescue NoMethodError; puts $!.message; end
begin; Base.new.plain(1); rescue NoMethodError; puts $!.message; end
class K
  def e(x) = super(x, 9) { |y| y + x }
  def f(x)
    n = 0
    r = super(x) { |y| n += y; n }
    [r, n]
  end
  def self.g(x) = super(x) { |y| y * x }
end
class S < K
  def method_missing(n, *a) = [:imm, n, a, block_given? ? yield(1) : nil]
end
class T < K
  def method_missing(n, *a, &b) = [:t, n, a, b&.call(2)]
  def self.method_missing(n, *a) = [:ct, n, a, block_given? ? yield(3) : nil]
end
def t
  yield
rescue NoMethodError => e
  [e.message, e.name, e.args]
end
[S, T, K].each { |k| p t { k.new.e(4) }, t { k.new.f(5) }, t { k.g(6) } }
class Q
  def i(a) = super
end
class R < Q
  def method_missing(n, *a) = [:imm, n, a, block_given?]
end
o = Q.new
def o.method_missing(n, *a) = [:sing, n, a]
p R.new.i(2)
begin; Q.new.i(1); rescue NoMethodError; puts $!.message; end
