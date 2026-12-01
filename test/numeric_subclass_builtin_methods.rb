# A subclass of Numeric gets the methods CRuby's Numeric defines over the
# operators the subclass gives (builtins/numeric.rb)
class Money < Numeric
  def initialize(cents) = @cents = cents
  def <=>(other) = @cents <=> other
  def -@ = Money.new(-@cents)
  def <(other) = @cents < other
  def >(other) = @cents > other
  def to_i = @cents
  def inspect = "Money(#{@cents})"
end

m = Money.new(-5)
p m.abs
p m.negative?
p m.to_int
p m.magnitude
p m.positive?
p m.zero?
p m.nonzero?
p m.integer?
p m.real?
p 3.abs
p -2.5.abs
p 0.zero?
Cls = Class.new(Numeric) do
  def <(o) = false
  def >(o) = true
  def ==(o) = false
  def to_i = 7
end
c = Cls.new
p c.negative?
p c.positive?
p c.to_int
class Price < Numeric
  def initialize(cents) = @cents = cents
  def <(other) = @cents < other
  def to_i = @cents
  def to_f = @cents / 100.0
end
q = Price.new(-1234)
p q.floor
p q.ceil
p q.round
p q.truncate
p q.round(1)
