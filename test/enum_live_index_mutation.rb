# spinel: gc-stress
a = [1, 2]
indices = a.each_index
p indices.map { |i| a << 3 if i == 0; i }
h = {a: 1, b: 2, c: 3}
values = h.each_value.with_index(4)
p values.map { |v, i| h.delete(:b) if v == 1; [v, i] }

a = [1, 2]
e = a.each_index.each_with_index
a << 3
p e.to_a
b = [4, 5]
q = b.each_index
p q.with_index(3).map { |i, j| b << 6 if i == 0; [i, j] }
