# x.method(:m) on a value of several classes: where each class has one m, where a module has the only one, and where a
# name has two versions in one class or a prepended module has one, each capture keeps the version it met.
class A
  def one(a) = a + 1
  def two(a) = a + 2
  def pre(a) = a + 3
end

class B
  def one(a) = a * 10
  def two(a) = a * 20
  def pre(a) = a * 30
end

module Mod
  def mod(a) = [:mod, a]
end

class A
  include Mod
end

class B
  def mod(a) = [:b, a]
end

module Pre
  def pre(a) = [:pre, super]
end

xs = [A.new, B.new]
xs.each do |x|
  f = x.method(:one)
  p f.call(4), f.arity
  g = x.method(:mod)
  p g.call(5), g.owner
  h = x.method(:two)
  p h.call(6)
end

class A
  def two(a) = a - 2
end
A.prepend Pre

xs.each do |x|
  f = x.method(:one)
  p f.call(4)
  h = x.method(:two)
  p h.call(6)
  i = x.method(:pre)
  p i.call(7)
end
