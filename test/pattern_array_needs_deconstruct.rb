# an array pattern takes only what answers deconstruct
class ToA
  def to_a = [1, 2]
end
class Each
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class Ary
  def to_ary = [1, 2]
end
class Dec
  def deconstruct = [1, 2]
end
S = Struct.new(:a, :b)
def m(o)
  case o
  in [x, y] then [:two, x, y]
  in [x, *r] then [:rest, x, r]
  else :none
  end
end
def f(o)
  case o
  in [*, 2, *] then :find
  else :none
  end
end
[ToA.new, Each.new, Ary.new, Dec.new, S.new(1, 2), [1, 2], { a: 1, b: 2 }, 1..2, [1, 2].each, nil, "ab"].each do |o|
  puts "#{o.class}: #{m(o).inspect} #{f(o).inspect}"
end
e = Each.new
p((case e; in [x, y] then [x, y]; else :none; end))
t = ToA.new
p((case t; in [x, y] then [x, y]; else :none; end))
r = 1..2
p((case r; in [x, y] then [x, y]; else :none; end))
h = { a: 1, b: 2 }
p((case h; in [x, y] then [x, y]; else :none; end))
begin
  e => [x, y]
rescue NoMatchingPatternError => ex
  puts ex.class
end
