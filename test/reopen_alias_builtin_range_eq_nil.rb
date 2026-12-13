# A reopened Range#== that calls the builtin == through an alias with a
# nil operand: the alias runs the builtin, and the reopened == is not
# called again
class Range
  alias eq_without ==
  def ==(o)
    $calls += 1
    raise "recursion" if $calls > 20
    n = nil
    [eq_without(nil), self.eq_without(nil), (eq_without(nil) ? 1 : 2), !eq_without(nil),
     eq_without(n), eq_without(o)]
  end
end
$calls = 0
xs = [(1.0..2.0), 0]
p(xs[0] == (1.0..2.0))
p(xs[0] == nil)
p $calls

# the builtin != calls the reopened ==
class Range
  alias ne_without !=
  def ==(o)
    return :req if o.nil?
    [ne_without(nil), self.ne_without(nil), !ne_without(nil), (ne_without(nil) ? 1 : 2)]
  end
end
p(xs[0] == (1.0..2.0))
p(xs[0] == nil)
p(xs[0] != nil)
