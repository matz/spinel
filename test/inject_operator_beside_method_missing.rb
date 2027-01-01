# `inject` with an operator in a program with a method_missing: a builtin folds,
# ignoring the block beside a start value, and the object gets the call as written.
class Proxy
  def method_missing(n, *a) = block_given? ? [n, a, yield(3, 4)] : [n, a]
  def respond_to_missing?(*) = true
end
class Other
  def method_missing(n, *a, &b) = b ? [:other, b.call(5, 6)] : super
  def respond_to_missing?(*) = true
end
class Bag
  include Enumerable
  def each = [1, 2, 3].each { |x| yield x }
end
def fold(t) = t.inject(10, :+) { |a, b| a * b }
def red(t, op) = t.reduce(1, op) { |a, b| raise "never" }
[Proxy.new, Other.new, [1, 2], 1..3, Bag.new, [2.5]].each { |t| p fold(t) }
p red([2, 3], :*), red(1..4, "+")
p fold(["a"]) rescue p $!.class
begin; fold(3); rescue NoMethodError => e; puts e.message; end
class Plain
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
def held(op) = [1, 2, 3].reduce(2, op)
op = :*
xs = [1, 2, 3]
p xs.reduce(2, op), xs.inject(op), held(:+), (1..4).inject(op), { a: 1 }.values.inject(op)
def any(t, op) = t.inject(op)
p any([1, 2, 3], :+), any(Plain.new, :+), any([2, 3], "*")
def strs(a) = a.inject("x", "+")
p strs(%w[a b]), strs(Plain.new)
mul = "*"
p [2, 5].inject(mul), xs.map(&:to_f).reduce(1.0, op)
