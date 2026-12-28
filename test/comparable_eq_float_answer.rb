# spinel: share
# Comparable's == reads the answer of a <=> as CRuby's rb_cmpint does: above 0,
# below it, or else equal, which NaN is, being neither. nil is no answer. It is
# read alike by a superclass's `self == x`, by a typed operand and by a boxed one.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o == 7
  def eq(o) = [self == o, self != o, self === o]
end

# a Float
class Plain < Value
  include Comparable
  def <=>(o) = (@n - o.n) * 1.0
end

class Unknown < Value
  include Comparable
  def <=>(o) = Float::NAN
end

# a Float or nil
class Partial < Value
  include Comparable
  def <=>(o) = o.is_a?(Value) ? (@n - o.n) * 1.5 : nil
end

# a Float, an Integer or nil
class Either < Value
  include Comparable
  def <=>(o)
    return nil unless o.is_a?(Value)
    @n.is_a?(Float) ? @n - o.n : @n <=> o.n
  end
end

# any of them, or none
class Listed < Value
  include Comparable
  def <=>(o) = o.is_a?(Value) ? [0, 0.0, Float::NAN, 1, -0.5][o.n] : nil
end

p (0..5).map { |i| Listed.new(0).eq(Listed.new(i)) }, Listed.new(0).eq(nil)
p (0..5).map { |i| Listed.new(0) == Listed.new(i) }, [Listed.new(0), nil].map { |x| x == Listed.new(5) }

INF = Float::INFINITY
[Plain, Partial, Either].each do |k|
  a = k.new(INF)   # (INF - INF is NaN)
  b = k.new(1)
  p [k, a.eq(k.new(INF)), a.eq(b), b.eq(k.new(1)), b.eq(k.new(2)), b.eq(b)]
  p [a == k.new(INF), a != k.new(INF), [a].include?(k.new(INF)), [a, b].index(k.new(1)), [a] == [k.new(INF)]]
end
p Partial.new(1).eq(3), Partial.new(1).eq(nil), Either.new(1.5).eq("x"), Either.new(1.5).eq(Either.new(1.5))
p Unknown.new(1).eq(Unknown.new(2)), Unknown.new(1).eq(7), [Unknown.new(1), 7].map { |x| x == 8 }

# the operands typed
p Plain.new(INF) == Plain.new(INF), Plain.new(INF) != Plain.new(INF), Plain.new(1) == Plain.new(2)
p Unknown.new(1) == Unknown.new(2), Unknown.new(1) != Unknown.new(2), Unknown.new(1) === Unknown.new(2)
p Partial.new(INF) == Partial.new(INF), Partial.new(INF) != Partial.new(INF), Partial.new(1) == Partial.new(2)

# an answer known to be zero, not zero, NaN or none where the program starts
class Zero < Value
  include Comparable
  def <=>(o) = ARGV.empty? ? 0.0 : nil
end

class Above < Value
  include Comparable
  def <=>(o) = ARGV.empty? ? 1.5 : nil
end

class Neither < Value
  include Comparable
  def <=>(o) = ARGV.empty? ? Float::NAN : nil
end

class Never < Value
  include Comparable
  def <=>(o) = ARGV.empty? ? nil : 0.0
end

p Zero.new(1).eq(1), Above.new(1).eq(1), Neither.new(1).eq(1), Never.new(1).eq(1)
p Zero.new(1) == Zero.new(2), Above.new(1) == Above.new(2), Neither.new(1) == Neither.new(2), Never.new(1) == Never.new(2)

# below a class that is Comparable itself, with an Integer <=>
class Whole
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n - o.n
end

class Part < Whole
  def <=>(o) = (@n - o.n) * 0.5
end

class Lost < Whole
  def <=>(o) = Float::NAN
end

def all(a, b) = [a == b, a != b, a === b]
p all(Whole.new(1), Whole.new(1)), all(Part.new(1), Part.new(1)), all(Part.new(1), Whole.new(2)), all(Lost.new(1), Whole.new(2))
[Whole.new(1), Part.new(1), Lost.new(3)].each { |x| p x == Whole.new(1), x != Whole.new(1) }
