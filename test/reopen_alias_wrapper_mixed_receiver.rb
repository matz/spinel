class Time
  alias plus_b +
  alias minus_b -
  alias eq_b ==
  alias ne_b !=
  def +(o) = plus_b(o)
  def -(o) = minus_b(o)
  def ==(o) = eq_b(o)
  def !=(o) = ne_b(o)
end
class Range
  alias pct_b %
  alias eq_b ==
  alias ne_b !=
  def %(o) = pct_b(o)
  def ==(o) = eq_b(o)
  def !=(o) = ne_b(o)
end
xs = [Time.at(10).utc, (1..10), 3, nil]
o = [2, nil][0]
xs.each do |x|
  case x
  when Time
    p((x + o).to_i)
    p((x - o).to_i)
    p x == xs[0]
    p x != xs[0]
    p x == nil
    p x != 5
  when Range
    p((x % o).to_a)
    p x == (1..10)
    p x != (1..10)
    p x == xs[0]
    p x != nil
  end
end
