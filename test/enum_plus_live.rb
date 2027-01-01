def append(x) = x + [5]
p append([1])
a = [1]
e = append(a.each)
p e, e.size, e.with_index.to_a
begin
  p e.next
rescue NoMethodError => ex
  p ex.class
end
a << 2
p e.size, e.to_a
