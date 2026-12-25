class Range
  def twice = to_a * 2
end
def f(r) = r.twice
p f("x".."z")
p f(1..2)
