class ToA
  def to_a = [1, 2]
end
class OnlyEach
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class Missing
  def method_missing(n, *a) = n == :deconstruct ? [:mm, 3] : super
  def respond_to_missing?(n, p = false) = n == :deconstruct || super
end
class MissingQuiet
  def method_missing(n, *a) = [n, 4]
end
class Own
  def deconstruct = [7, 8]
end
S = Struct.new(:a, :b)
ST = Struct.new(:a, :b) do
  def to_a = [9]
end
D = Data.define(:q, :r)
def try
  yield
rescue NoMethodError => e
  e.message
end
def pat(o)
  case o
  in [x, y] then [x, y]
  else :none
  end
end
# typed
a = ToA.new;          p try { a.deconstruct }, a.respond_to?(:deconstruct)
b = OnlyEach.new;     p try { b.deconstruct }, b.respond_to?(:deconstruct)
c = Missing.new;      p try { c.deconstruct }, c.respond_to?(:deconstruct)
d = MissingQuiet.new; p try { d.deconstruct }, d.respond_to?(:deconstruct)
e = Own.new;          p try { e.deconstruct }, e.respond_to?(:deconstruct)
f = S.new(1, 2);      p try { f.deconstruct }, f.respond_to?(:deconstruct)
g = ST.new(1, 2);     p try { g.deconstruct }, g.respond_to?(:deconstruct)
h = D.new(q: 5, r: 6); p try { h.deconstruct }, h.respond_to?(:deconstruct)
i = [3, 4];           p try { i.deconstruct }, i.respond_to?(:deconstruct)
p pat(c), pat(d)
# boxed
[a, b, c, d, e, f, g, h, i, { x: 1 }, 5, nil].each do |x|
  p [x.class, try { x.deconstruct }, x.respond_to?(:deconstruct), pat(x)]
end
# typed subjects
p((case c; in [x, y] then [x, y]; else :none; end))
p((case d; in [x, y] then [x, y]; else :none; end))
p((case c; in [*, 3, *] then :found; else :none; end))
c => [k, l]
p k, l
p((c in [_, _, _]))
class Bad
  def method_missing(n, *a) = 5
  def respond_to_missing?(n, p = false) = true
end
begin
  p((case Bad.new; in [x] then x; else :none; end))
rescue TypeError => ex
  p ex.message
end
begin
  p pat(Bad.new)
rescue TypeError => ex
  p ex.message
end
require "delegate"
sd = SimpleDelegator.new([5, 6])
p pat(sd), (sd in [x, y])
class Sub < Missing; end
p pat(Sub.new), (Sub.new in [:mm, z]), z
