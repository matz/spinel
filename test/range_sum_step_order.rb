class Range
  def each
    yield 9
    raise "late"
  end
end
begin
  p (1..3).sum { "x" }
rescue => e
  p e.class
end
begin
  block = proc { |x| p :block; x }
  p (1..3).sum(0.5, &block)
rescue => e
  p e.message
end
