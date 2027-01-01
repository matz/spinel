a = [3, 1, 2, 2]
c = a
c[c.size + 2] = 9
b = [1].flat_map { a }
i = 0
while i < b.size
  v = b[i]
  p v
  i += 1
end

d = [1].collect_concat { |x| next a if x == 1; [x] }
i = 0
while i < d.size
  w = d[i]
  p w
  i += 1
end
