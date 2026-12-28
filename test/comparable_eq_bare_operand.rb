# spinel: share
# A <=> that hands its operand to a number's, below a superclass that compares
# itself. Integer#<=> asks another object for its #coerce alone, not for its ==,
# and answers nil without one: such an object equals the bare number and itself,
# and no other object, not even one of its own class.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def eq(x) = self == x
  def ne(x) = self != x
  def eqq(x) = self === x
end

class Bare < Value
  include Comparable
  def <=>(x) = @n <=> x
end

p Bare.new(1).eq(Bare.new(1))

[Bare.new(2), Bare.new(2.5)].each do |a|
  [a, a.n, a.n + 1, Bare.new(a.n), Value.new(a.n), nil, "2"].each { |x| p [a.eq(x), a.ne(x), a.eqq(x)] }
end
p [Bare.new(1) == Bare.new(1), Bare.new(1) != Bare.new(1), Bare.new(1) === Bare.new(1)]
p [Bare.new(1), Bare.new(2)].include?(Bare.new(2)), [Bare.new(1), Bare.new(2)].index(2)

# a number, or a Range of them, asks the == of no object it compares with
class Asked
  def ==(x) = raise("== of #{x}")
end

asked = Asked.new
p 1 <=> asked, [1, 2.5, Rational(1, 2)].map { |r| r <=> asked }, [1, 2] <=> [asked, 2]
[asked, 2, "2"].each { |x| p [1 <=> x, 2.5 <=> x, (1..3) === x, (1.0..3.0).cover?(x)] }
p [asked, 2, 5].map { |x| case x when 1..3 then :in else :out end }

# nor of one that has a #coerce
class Metres
  def initialize(n) = @n = n
  def coerce(x) = [x, @n]
  def ==(x) = raise("== of #{x}")
end

[Metres.new(1), Metres.new(4)].each { |x| p [1 <=> x, 2.5 <=> x] }
