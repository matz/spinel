class Range
  alias pct_b %
  def %(o) = pct_b(o)
end
r = (1..10)
o = [2, nil][0]
p r.pct_b(o).to_a
p((r % o).to_a)
x = [(1..10), 3]
p x.map { |v| v.is_a?(Range) ? (v % o).to_a : 0 }
