def consume(e)
  p e.to_a
  p e.each { |*xs| p xs; xs }
end

a = (1..3).flat_map
b = (1..3).partition
class Range
  def each
    yield
    yield [1, 2]
    yield 9, 10
  end
end
consume(a)
consume(b)
