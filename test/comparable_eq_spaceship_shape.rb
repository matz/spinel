# spinel: share
# Comparable's == asks a <=> that takes more than its operand, or answers
# neither an Integer nor a Float, as it asks any other: from a superclass's
# `self == x`, `self != x` and `self === x`, and on a boxed object.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o == 7
  def eq(o) = [self == o, self != o, self === o]
end

class Optional < Value
  include Comparable
  def <=>(o, by = 1) = o.is_a?(Value) ? @n * by <=> o.n * by : @n <=> o
end

class Keyword < Value
  include Comparable
  def <=>(o, by: 1) = o.is_a?(Value) ? @n * by <=> o.n * by : nil
end

class Rest < Value
  include Comparable
  def <=>(*os) = os.size == 1 && os[0].is_a?(Value) ? @n <=> os[0].n : nil
end

class Yielding < Value
  include Comparable
  def <=>(o)
    return yield(o) if block_given?
    o.is_a?(Value) ? @n <=> o.n : 1
  end
end

class Ratio < Value
  include Comparable
  def <=>(o) = Rational(o.is_a?(Value) ? @n - o.n : 1, 3)
end

# an object, which is asked its own > and <
class Gap
  def initialize(by) = @by = by
  def >(o) = @by > o
  def <(o) = @by < o
end

class Spaced < Value
  include Comparable
  def <=>(o) = Gap.new(o.is_a?(Value) ? @n - o.n : 1)
end

kinds = [Optional, Keyword, Rest, Yielding, Ratio, Spaced]
kinds.each do |k|
  a = k.new(1)
  p [k, a.eq(k.new(1)), a.eq(k.new(2)), a.eq(1), a.eq(7), a.eq(nil), a.eq(a)]
  xs = [k.new(2), k.new(1), nil]
  p [xs[1] == a, xs[0] == a, xs[0] != a, xs[1] === a, a == xs[1], xs.include?(a), xs.index(a), xs == [k.new(2), a, nil]]
end
p Value.new(1).eq(7), Value.new(1).eq(1)

# an object of any of them with one of any other
xs = kinds.map { |k| k.new(1) }
p xs.map { |x| xs.map { |y| x == y } }, xs.map { |x| x == 1 }, xs.map { |x| x == "s" }

# asked once a compare, and not of the same object
class Counted < Value
  include Comparable
  attr_reader :asked
  def <=>(o, *)
    @asked = (@asked || 0) + 1
    @n <=> o.n
  end
end

a = Counted.new(1)
b = Counted.new(1)
p a.eq(b), a.asked, a.eq(a), a.asked, [a, nil][0] == [b, nil][0], a.asked, [a, nil][0] == [a, nil][0], a.asked

# one that asks == again, of itself or of what it holds
class Again < Value
  include Comparable
  def <=>(o, by = 1) = self == o ? 0 : @n * by <=> o.n * by
end

p Again.new(1).eq(Again.new(1)), Again.new(1).eq(Again.new(2)), [Again.new(1), nil].include?(Again.new(1))

class Node
  include Comparable
  attr_reader :links
  def initialize = @links = [1]
  def <=>(o, *) = o.is_a?(Node) && @links == o.links ? 0 : 1
end

a = Node.new
b = Node.new
p [a, nil][0] == [b, nil][0]
a.links << b
b.links << a
p [a, nil][0] == [b, nil][0], [a, nil][0] == [a, nil][0], [a, nil].index(b)
