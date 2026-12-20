def read
  p (1..3).entries
end
class Range
  def each
    yield 1, 2
  end
end
read
class Range
  def each
    yield 3
  end
end
read
