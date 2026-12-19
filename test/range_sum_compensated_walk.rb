class Range
  def each
    yield 1.0e16
    yield 1.0
    yield -1.0e16
  end
end
p (1..3).sum(0.0) { |x| x }
p (1..3).sum { |x| x }
f = proc { |x| x }
p (1..3).sum(&f)
p (1..3).sum(&nil)
