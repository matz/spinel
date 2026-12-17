class Range
  undef each
end
e = (1..3).each_slice(2)
begin
  p e.to_a
rescue NoMethodError => x
  p x.name, x.receiver
end
