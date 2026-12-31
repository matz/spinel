# spinel: share
# As comparable_eq_reentry_method.rb, where the <=> compares no object of the
# program's, and the program gives a core class an == that asks == again.
$pair = []
$asked = 0
class NilClass
  def ==(o)
    $asked += 1
    $pair[0] == $pair[1]
  end
end

class Value
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    $pair = [self, o]
    [nil].include?(3) ? 0 : @n <=> o.n
  end
  def eq(o) = [self == o, self != o, self === o]
end

a = Value.new(2)
b = [Value.new(1), Value.new(2)]
p a.eq(b[1]), a.eq(b[0]), a.eq(a), a == b[1], a != b[0], b.include?(a), $asked
p a <=> b[0], a > b[0], b.max.n, $asked
