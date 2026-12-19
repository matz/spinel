class Range
  def each
    yield 9
    raise "boom"
  end
end
p (1..3).any?, (1..3).none?
