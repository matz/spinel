# A program's Object#<=> answers for an object whose class has no <=> of
# its own, typed or boxed, and orders a sort of them
class Object
  def <=>(other)
    rank <=> other.rank
  end

  def rank
    0
  end
end

class Box
  def initialize(n); @n = n; end
  def rank; @n; end
end

class Own
  def rank; 5; end
  def <=>(other); -1; end
end

class Ranked
  include Comparable
  def initialize(n); @n = n; end
  def rank; @n; end
end

Pt = Struct.new(:x) do
  def rank; x; end
end

a = Box.new(1)
b = Box.new(2)
p(a <=> b)
p(b <=> a)
r = a <=> Box.new(1)
p r
p(Own.new <=> a)
mixed = [a, 1, "s"]
p(mixed[0] <=> b)
p [Box.new(3), a, b].sort.map(&:rank)
p [Box.new(3), a, b].max.rank
p [Box.new(3), a, b].min.rank
p [Ranked.new(4), Ranked.new(2)].sort.map(&:rank)
p(Pt.new(3) <=> Pt.new(1))
p [Pt.new(3), Pt.new(1)].sort.map(&:x)
