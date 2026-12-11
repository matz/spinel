# Two classes alias `===` after a `case` whose `when` value only the run
# types: `===` on each is a version entry, whose else arm (no alias made
# yet) is Kernel's `===`, identity or the class's own `==`. Bag's `==`
# answers a boxed value (true, false or nil), and the else arm's dispatch
# of it typed itself from no base method, declaring an int temp its arms
# discarded into while the condition read it as a boxed value: the C did
# not compile.
class Bag
  attr_reader :h
  def initialize(h) = @h = h
  def include?(x) = @h.include?(x)
  def ==(other) = other.is_a?(Bag) ? @h == other.h : nil
end
class Span
  def initialize(lo, hi) = (@lo, @hi = lo, hi)
  def include?(x) = x >= @lo && x <= @hi
end
x = [Bag.new([1]), 5][ARGV.size]
s = [Span.new(3, 4), 5][ARGV.size]
p(case 1 when x then :in else :out end)
p(case 3 when s then :in else :out end)
y = [Bag.new([1]), 6][ARGV.size]
z = [Bag.new([2]), 7][ARGV.size]
p(case y when x then :eq else :ne end)
p(case z when x then :eq else :ne end)
p(case x when x then :eq else :ne end)
p(case 7 when x then :eq else :ne end)
class Bag; alias === include?; end
class Span; alias === include?; end
p(case 1 when x then :in else :out end)
p(case 2 when x then :in else :out end)
p(case 3 when s then :in else :out end)
p(case 9 when s then :in else :out end)
