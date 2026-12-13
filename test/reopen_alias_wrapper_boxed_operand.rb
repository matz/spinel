class Time
  alias plus_b +
  alias minus_b -
  alias eq_b ==
  def +(o) = plus_b(o)
  def -(o) = minus_b(o)
  def ==(o) = eq_b(o)
end
class Range
  alias pct_b %
  alias eq_b ==
  alias ne_b !=
  def %(o) = pct_b(o)
  def ==(o) = eq_b(o)
  def !=(o) = ne_b(o)
end
o = [2, nil][0]
t = Time.at(10).utc
p (t + o).to_i
p (t - o).to_i
p t.plus_b(o).to_i
p t.minus_b(o).to_i
q = [Time.at(10).utc, nil][0]
p t == q
p t.eq_b(q)
r = (1..10)
p((r % o).to_a)
p r.pct_b(o).to_a
rr = [(1..10), nil][0]
p r == rr
p r != rr
p r.eq_b(rr)
