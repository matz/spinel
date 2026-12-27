# A splice of a value out of a mixed container into a typed Array: CRuby
# splices it in as one element of its own, whatever its class.
w = { k: [3, "t"], j: nil }[:k][1]
b = [1.5, 2.5]
b[1, 1] = w
p b
c = [1.5, 2.5]
c[0..0] = w
p c
d = [1, 2, 3]
d[1, 2] = w
p d
n = { k: [3, 7], j: nil }[:k][1]
e = [1, 2]
e[0, 1] = n
p e
