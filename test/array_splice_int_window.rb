a = [0, "x", 2, 3, 4, 5, 6, 7]
row = [0, 1, 2, 3, 4]
row.shift
a[2, 4] = row
p a, row
a[-4, 4] = row
p a
a[5, 4] = row
p a
a[0, 2] = [nil, 9]
p a
a[2, 0] = []
p a
begin
  a.freeze
  a[1, 4] = row
rescue FrozenError => e
  p e.class, a
end
