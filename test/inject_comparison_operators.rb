# inject and reduce fold by a comparison operator, given as a Symbol or as
# a block argument, with or without a seed.
class A
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(A) && n == o.n
end
class B
  def ==(o) = :own
  def !=(o) = :ne
  def ===(o) = :eqq
end
class L
  include Enumerable
  def each
    yield 1
    yield 1
  end
end
class M
  def inject(o) = [:mine, o]
end
def t
  p yield
rescue NoMethodError, ArgumentError => e
  puts e.class, e.message
end
def f(a) = a.inject(:==)
t { [1, 1].inject(:==) }
t { [1, 2].inject(:!=) }
t { [1, 1].reduce(:===) }
t { ["a", "a"].inject(:==) }
t { [1.0, 1.0].inject(:==) }
t { [:a, :a].inject(:===) }
t { (1..2).inject(:==) }
t { [1].inject(:==) }
t { [].inject(:==) }
t { [1, 1].inject(true, :==) }
t { [1, 2].inject(true, &:==) }
t { [1, "a"].inject(:!=) }
t { [nil, nil].inject(:==) }
t { [[1], [1]].inject(:==) }
t { {a: 1}.inject(:==) }
t { [A.new(1), A.new(1)].inject(:==) }
t { [A.new(1), A.new(2)].inject(:!=) }
t { [B.new, 1].inject(:==) }
t { [B.new, 1].inject(:!=) }
t { [B.new, 1].inject(:===) }
t { [Integer, 1].inject(:===) }
t { [(1..3), 2].inject(:===) }
t { [/a/, "cat"].inject(:===) }
t { [3, 4].inject(:<=>) }
t { [3, 4].inject(&:<=>) }
t { [3, 4].inject(:<) }
t { [3, 4].inject(:>=) }
t { [3, "a"].inject(:<) }
t { [1, 2, 3].inject(:<) }
t { [1, 1].inject(&:==) }
t { L.new.inject(:==) }
t { [M.new, [1, 1]].map { |v| v.inject(:==) } }
t { [1, 1].each.inject(:==) }
p f([1, 1]), f(["a", "b"])
p [[1, 1], [1, 2]].map { |a| a.reduce(:==) }
p [1, 2, 3].inject(:+), [1, 2, 3].inject(&:*)
