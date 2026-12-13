class Range
  alias pct_b %

  def %(o) = pct_b(o)
end

q = nil
q ||= (Time.at(0)..Time.at(9))
p((q % 3).to_a.size)
