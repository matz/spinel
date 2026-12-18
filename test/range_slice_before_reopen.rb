size = 2
r = 1..3
e = r.each_slice(size)
size = 1
class Range
  def each
    yield 11
    yield 22
    yield 33
  end
end
p e.to_a, size
