# `k.new(...)` on a class value that may be a Struct whose own initialize
# yields builds it: the arm splices the initialize as a static `Point.new`
# does, with no block or `&nil` (the yield never runs), positionally, by
# keyword, or with the arguments splatted. It had no arm at all and raised
# NoMethodError.
Point = Struct.new(:x, :y) do
  def initialize(*a)
    super(*a)
    yield self if block_given?
  end
end
Opt = Struct.new(:a, :b, keyword_init: true) do
  def initialize(**kw)
    super(**kw)
    yield self if block_given?
  end
end
class Plain
  attr_reader :v
  def initialize(v = 0, w = 0) = (@v = v + w)
  def inspect = "#<Plain #{@v}>"
end

def bare(k, a, b) = k.new(a, b)
def none(k, a, b) = k.new(a, b, &nil)
def spread(k, *args) = k.new(*args)
def kw(k, **h) = k.new(**h)

[Plain, Point].each do |k|
  p bare(k, 1, 2)
  p none(k, 1, 2)
  p spread(k, 4, 5)
  p spread(k, 6)
end
p kw([Opt][0], a: 1, b: 2)
