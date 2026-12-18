class Range
  def each
    raise "unexpected" if yield(9)
    yield 10
    raise "late"
  end
end
p (1..3).first(1)
