# A <=> whose operand parameter takes nil and a number: the comparison
# dispatch (sort, max, Comparable) hands the parameter its nil-holding slot.
class Loud
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o.nil? ? nil : o.is_a?(Integer) ? @n <=> o : @n <=> o.n
end
a = Loud.new(1)
p(a <=> nil, a <=> 1, a <=> 0, a <=> Loud.new(5))
p [Loud.new(3), Loud.new(1)].sort.map(&:n), [Loud.new(3), Loud.new(1)].max.n
p a == Loud.new(1), a < Loud.new(2)
class Fl
  def initialize(x) = @x = x
  def <=>(o) = o ? @x <=> o : nil
end
f = Fl.new(1.5)
p(f <=> nil, f <=> 2.5, f <=> 0.5)
p [Fl.new(1.0)].sort.size
