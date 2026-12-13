class Range
  alias pct_b %

  def %(o) = pct_b(o)
end

q = rand < 2 ? ("a".."e") : 1
p((q % 2).to_a) if q.is_a?(Range)
