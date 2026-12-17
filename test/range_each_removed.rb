def walk
  (1..3).map { |x| x }
end
def slices
  (1..3).each_slice(2)
end
p walk, slices.to_a
class Range
  undef each
end
begin
  p walk
rescue NoMethodError => e
  p e.name
end
begin
  p slices.to_a
rescue NoMethodError => e
  p e.name
end
