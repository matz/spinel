# A key belongs to the yielded element, even if the block replaces it.
a = [1, 2]
p(a.uniq { a[0] = 9; 0 })
p a

b = [+"a", +"b"]
p(b.uniq! { b[0] = +"z"; GC.start; 0 })
p b

c = [nil, 2, 3]
p(c.uniq! { |v| v = 1; c[0] = 9; v })
p c

d = [1.0, 2.0]
p(d.uniq { |v| v = 8.0; d[0] = 9.0; v })
