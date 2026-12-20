class Range
  def each
    yield 3
    raise "late"
  end
end
check = proc { |n| p n; n.odd? }
begin
  p (1..3).partition(&check)
rescue RuntimeError => e
  p e.message
end
