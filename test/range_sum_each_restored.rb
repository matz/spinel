def total
  p (1..3).sum(0.0)
rescue NoMethodError => e
  p e.name
end
total
class Range
  undef each
end
total
class Range
  def each
    yield 42
  end
end
total
