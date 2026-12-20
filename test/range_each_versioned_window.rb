def window
  (1..3).each_slice(2)
end
a = window
p window.to_a
class Range
  undef each
end
begin
  p a.to_a
rescue NoMethodError => e
  p e.name
end
b = window
class Range
  def each
    yield 11
    yield 4
  end
end
p b.to_a
