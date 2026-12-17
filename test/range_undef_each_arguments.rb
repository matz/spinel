class Range
  undef each
end

r = 1..3
p r.sum, r.sum(10)
a = 0
begin
  r.zip([a=1], [a=2], [a=3], [a=4], [a=5], [a=6], [a=7], [a=8], [a=9])
rescue NoMethodError => e
  p e.name, a
end

begin
  r.zip([1 / 0], [], [], [], [], [], [], [], [])
rescue ZeroDivisionError => e
  p e.class
end

class Range
  def each
    yield 9
  end
end
p r.sort
