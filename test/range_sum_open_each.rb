class Range
  def each
    p :walk
    yield 9
  end
end
def total(r)
  p r.sum
  p r.sum(5)
end
total(1..3)
total(1..)
total(..3)
total(Range.new(1, nil))
p (1..).sum((p :seed; 3))

class Range
  undef each
end
begin
  p (..3).sum(2)
rescue NoMethodError => e
  p e.name
end
begin
  total(1..)
rescue NoMethodError => e
  p e.name
end
total(1..3)
