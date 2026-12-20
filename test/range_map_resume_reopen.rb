e = (1..3).map
p e.size
p e.to_a
class Range
  def each
    yield 42
  end
end
p e.to_a
class Range
  def each
    yield 9
  end
end
p e.to_a
