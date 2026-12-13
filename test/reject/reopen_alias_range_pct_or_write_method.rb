class Range
  alias pct_b %

  def %(o) = pct_b(o)
end

def f(x = nil)
  x ||= ("a".."e")
  (x % 2).to_a
end
p f
