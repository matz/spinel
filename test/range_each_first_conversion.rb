class Count
  def initialize
    @n = 0
  end
  def to_int
    @n += 1
    p @n
    @n
  end
end

class Range
  def each
    p :walk
    yield 11
    yield 22
    yield 33
  end
end
p (1..3).first(Count.new)
