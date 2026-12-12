# A copy of an Array read out of a boxed slot holds what is pushed onto it
row = [1, "widget", nil]
row[2] = [0.5, 1.5]
c = row[2].dup
c << 7
p c, c.last / 2
p row[2]

row[2] = ["red", "blue"]
d = row[2].clone
d << 42
p d
p row[2]

e = row[2].dup.freeze.dup
e.push(:x)
p e
