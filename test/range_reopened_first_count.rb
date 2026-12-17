class Range
  def each
    p :walk
    yield 9, 10
    yield 4, 5
  end
end
p (1..3).first(1.5)
p (1..3).first(-0.5)
begin
  p (1..3).first(1 << 62)
rescue ArgumentError => e
  p e.message
end
begin
  p (..3).first(0)
rescue RangeError => e
  p e.message
end
