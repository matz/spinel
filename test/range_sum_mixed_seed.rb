class Range
  def each
    p :walk
    yield 9
  end
end
def f(r,seed)
  r.sum((p :seed;seed))
end
p f(1..3, 0), f(1..3, 0.5), f(1.., 2)
