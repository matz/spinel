class Range
  undef each
end
size = 2
e = (1..3).each_slice(size)
size = 1
f = (1..3).each_cons(2)
begin
  p f.to_a
rescue NoMethodError => x
  p x.receiver
end
class Range
  def each
    yield 9
    yield 8
    yield 7
  end
end
p size, e.to_a, f.to_a
