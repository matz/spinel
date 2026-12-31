a = (0...16).to_a
row = [20, 21, 22, 23]
[4, 8, 1, 0, -3, 32, 7].each do |n|
  a.rotate!(n)
  a[4, 4] = row
  p a
end
a[0, a.length] = a
p a
a.freeze
begin
  a[4, 4] = row
rescue FrozenError => e
  p e.class
end
begin
  a.rotate!(4)
rescue FrozenError => e
  p e.class
end
