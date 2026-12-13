class Range
  alias pct_b %

  def %(o) = pct_b(o)
end

q = nil
q ||= ("a".."e")
r = q
p((r % 2).to_a)
