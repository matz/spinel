class Range
  undef_method :each
end
e = (1..3).map
c = (1..3).collect
class Range
  def each
    yield 9, 10
  end
end
p e.to_a, c.to_a
