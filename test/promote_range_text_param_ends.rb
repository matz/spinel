# A Range whose ends are parameters or instance variables that hold a
# String or a Symbol on one call and an Integer on another is a Range of
# what the ends are, under --int-overflow=promote too.
def mk(x, y) = x..y
p mk("p", "r").to_a
p mk(:a, :c).to_a
p mk(1, 3).to_a
p mk("a", "e").include?("c"), mk(2, 9).include?(5)
def ex(x, y) = (x...y)
p ex("a", "d").to_a, ex(1, 4).sum
def within(v, lo, hi)
  case v
  when lo..hi then :in
  else :out
  end
end
p within("m", "a", "z"), within(5, 1, 3), within(:b, :a, :c)
class Span
  def initialize(a, b) = (@a = a; @b = b)
  def r = @a..@b
  def size = (@a..@b).count
end
p Span.new(1, 3).r.to_a, Span.new(1, 4).size
p Span.new("x", "z").r.to_a, Span.new("a", "d").size
p Span.new(:x, :z).r
def each_of(lo, hi)
  out = []
  (lo..hi).each { |e| out << e }
  out
end
p each_of(3, 6), each_of("aa", "ad")
