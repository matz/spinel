class Range
  def each
    yield "x"
    raise "late"
  end
end
begin
  p (1..3).sum(0.5)
rescue StandardError => e
  p e.class
end

p (1..3).sum(2)
