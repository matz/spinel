# A reopened Time or Range operator that calls the same operator on a boxed
# receiver inside: the inner call is the reopened method again, and a call
# through an alias that captured the builtin is the builtin.
class Time
  alias_method :plus_without, :+
  def +(o)
    if o == 0 then plus_without(100) else [self, 1][0] + 0 end
  end
  alias_method :eq_without, :==
  def ==(o)
    return eq_without(o) if o.is_a?(Time)
    [self, 1][0] == Time.at(o)
  end
end

a = [Time.at(5), 1]
p (a[0] + 1).to_i, (a[0] + 0).to_i
p a[0] == 5, a[0] == 6, a[0] == Time.at(5)
p Time.at(5) == 5, Time.at(5) == a[1]

class Range
  alias_method :eq_without, :==
  def ==(o)
    return eq_without(o) if o.is_a?(Range)
    [self, 1][0] == (o..o)
  end
  alias_method :mod_without, :%
  def %(o)
    return mod_without(o) if o == 2
    ([self, 1][0] % 2).to_a
  end
end

r = [1..1, 1.0..1.0, 3, 1..10]
p r[0] == 1, r[0] == 2, r[0] == (1..1), r[1] == r[0], r[0] == r[1]
p (1..1) == (1..1), (1..1) == (1..2)
p r[3] % 3
