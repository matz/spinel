class Range
  def each(required)
    yield required
  end
end
begin
  e = (1..3).map
  p :created, e.size
  p e.to_a
rescue ArgumentError => error
  p error.message
end
