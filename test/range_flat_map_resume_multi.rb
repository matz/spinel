class Range
  undef each
end
e = (1..3).flat_map
class Range
  def each
    yield 9, 10
  end
end
p e.to_a
