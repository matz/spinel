# Class.new(Numeric): an anonymous subclass of Numeric, as `class N < Numeric` defines one.
c = Class.new(Numeric) do
  attr_reader :v

  def initialize(v) = @v = v
  def inspect = "n(#{@v})"
  def to_s = "n"
  def <=>(other) = @v <=> other.v
  def coerce(other) = [other, @v]
end
n = c.new(3)
p n, c.superclass, c.name, "#{n}"
p n.is_a?(Numeric), n.is_a?(Comparable)
p 1 + n, 10 * n
p n < c.new(4), [c.new(2), n, c.new(1)].max
Money = c
p Money.new(1).class, Money.name
p Class.new(c).new(5)
