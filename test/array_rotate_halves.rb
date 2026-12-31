a = [0, "x", :y, nil, 4, 5, 6, 7]
[4, -4, 12, 0, 1, -3, 8, 35].each { |n| p a.rotate!(n) }
b = a * 17
b[68] = "middle"
original = b.dup
p b.rotate!(68).equal?(b), b.first, b[68]
p b.rotate!(-68) == original
p [1, "two", 3.0].rotate!(2), [].rotate!(3)
begin
  [1, "b"].freeze.rotate!
rescue FrozenError => e
  puts e.message
end
