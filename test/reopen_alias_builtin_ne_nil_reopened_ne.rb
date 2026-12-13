# A != captured by an alias asks the reopened ==, never the reopened !=, with a nil operand too;
# an ordinary != asks the reopened !=
class Range
  alias ne_without !=
  def ==(o)
    return false if o.nil?
    pick = [1, 2].first == 1 ? ne_without(nil) : :other
    [ne_without(nil), self.ne_without(nil), !ne_without(nil), (ne_without(nil) ? 1 : 2), pick]
  end
  def !=(o)
    puts "reopened !="
    true
  end
end
xs = [(1.0..2.0), 0]
p(xs[0] == (1.0..2.0))
p(xs[0] == nil)
p(xs[0] != nil)
p(xs[0] != (1.0..2.0))
