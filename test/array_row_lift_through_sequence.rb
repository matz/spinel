# A row of a literal Array that is a sequence answering a new typed Array
# (`(f; a.dup)`, `(f; s.bytes)`) is lifted to the general Array as the
# plain row is, so a store of another kind into it fits.
i = [("emi".dup; [("emi".dup; 1), ("emi".dup; 2)]), (Object.new; [("emi".dup; 3), ("emi".dup; 4)].dup)]
i[("emi".dup; 1)][1] += 1.5
p ("emi".dup; i)

s = "ab"
r = [[1, 2], (Object.new; s.bytes)]
r[1][1] += 1.5
p r

j = [[1, 2], (s.size; [3, 4].map { |x| x + 1 })]
j[1] << 2.5
p j

h = {a: (Object.new; s.bytes)}
h[:a] << 0.5
p h[:a]

k = [[1], (Object.new; s.size > 1 ? s.bytes : [7])]
k[1][0] = 1.25
p k
