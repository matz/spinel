# spinel: int64
class Range
  def each
    p :walk
    yield 9, 10
    yield 4, 5
  end
end
begin
  p (1..3).first(1 << 62)
rescue ArgumentError => e
  p e.message
end
