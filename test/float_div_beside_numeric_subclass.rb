# spinel: int64
# Float#div is Numeric's, so a program with a Numeric subclass of its own runs
# the Float through the same method as the subclass's instances.
class Tick < Numeric
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def /(other) = Tick.new(n / (other.is_a?(Tick) ? other.n : other))
  def <=>(other) = n <=> (other.is_a?(Tick) ? other.n : other)
  def to_f = n.to_f
  def floor(ndigits = 0) = n.floor
end

p 7.0.div(2), 7.5.div(2.5), -3.0.div(2), 7.0.div(3r), 1e20.div(3).class
x = [7.5, "a"][0]
p x.div(2)
p Tick.new(7).div(2), Tick.new(-7).div(2)
def half(v) = v.div(2)
p half(9.0), half(9), half(9r), half(Tick.new(9))
[0, 0.0].each do |z|
  begin
    7.0.div(z)
  rescue ZeroDivisionError => e
    p e.message
  end
end
begin
  Tick.new(1).div(0)
rescue ZeroDivisionError => e
  p e.message
end
begin
  7.0.div("a")
rescue TypeError => e
  p e.message
end
