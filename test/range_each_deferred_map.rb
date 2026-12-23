class Range
  def each
    p :walk
    yield 7
    yield 8
  end
end
m = (1..3).map
p :ready, m.size
p m.to_a
