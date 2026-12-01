# A program's reopening of Numeric reaches its own subclass: the methods
# take self boxed, and a subclass instance is boxed for them (direct
# calls and the to_int conversion bridges)
class Numeric
  def negative? = self < 0
  def positive? = self > 0
  def zero? = self == 0
  def nonzero? = zero? ? nil : self
  def abs = negative? ? -self : self
  def magnitude = abs
  def to_int = to_i
  def integer? = false
  def real? = true
end

class Money < Numeric
  def initialize(cents) = @cents = cents
  def <=>(other) = @cents <=> other
  def -@ = Money.new(-@cents)
  def <(other) = @cents < other
  def >(other) = @cents > other
  def ==(other) = @cents == other
  def to_i = @cents
  def inspect = "Money(#{@cents})"
end

m = Money.new(-5)
p m.abs
p m.negative?
p m.positive?
p m.to_int
p m.zero?
p m.nonzero?
p m.integer?
p 3.abs
p -2.5.abs
p 0.zero?
