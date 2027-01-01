# spinel: share
# Comparable's == reads the answer of a <=> as CRuby's rb_cmpint does: above 0,
# below it, or else equal, which NaN is, being neither. nil is no answer. It is
# read alike by a typed operand and by a boxed one.
class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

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

p (0..5).map { |i| all(Listed.new(0), Listed.new(i)) }, all(Listed.new(0), nil)
p (0..5).map { |i| Listed.new(0) == Listed.new(i) }, [Listed.new(0), nil].map { |x| x == Listed.new(5) }

INF = Float::INFINITY
[Plain, Partial, Either].each do |k|
  a = k.new(INF)   # (INF - INF is NaN)
  b = k.new(1)
  p [k, all(a, k.new(INF)), all(a, b), all(b, k.new(1)), all(b, k.new(2)), all(b, b)]
  p [a == k.new(INF), a != k.new(INF), [a].include?(k.new(INF)), [a, b].index(k.new(1)), [a] == [k.new(INF)]]
end
p all(Partial.new(1), 3), all(Partial.new(1), nil), all(Either.new(1.5), "x"), all(Either.new(1.5), Either.new(1.5))
p all(Unknown.new(1), Unknown.new(2)), all(Unknown.new(1), 7), [Unknown.new(1), 7].map { |x| x == 8 }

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

p all(Zero.new(1), 1), all(Above.new(1), 1), all(Neither.new(1), 1), all(Never.new(1), 1)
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

p all(Whole.new(1), Whole.new(1)), all(Part.new(1), Part.new(1)), all(Part.new(1), Whole.new(2)), all(Lost.new(1), Whole.new(2))
[Whole.new(1), Part.new(1), Lost.new(3)].each { |x| p x == Whole.new(1), x != Whole.new(1) }
