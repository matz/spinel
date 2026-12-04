# An index op-assign (or a store) of a Float or a Rational into a row of an
# Integer table, where the row is not written in the table's own literal: a
# row a block builds (Array.new(n) { [0, 0] }, a map's), a fill's row, or a
# row a local or a call holds. The row becomes the general Array.
g = Array.new(2) { [0, 0] }
g[0][1] += 0.5
p g
b = (1..2).map { [0, 0] }
b[0][1] += 0.5
p b
c = Array.new(2) { Array.new(2, 0) }
c[0][0] += 0.25
p c
d = Array.new(2) { [0, 0] }
d[1][1] /= 2.0
p d
r = [3, 4]
e = [r]
e[0][1] += 1.5
p e, r
s = [3, 4]
f = [[1, 2], s]
f[1][1] += 1.5
p f
def mk = [3, 4]
h = [mk, [1, 2]]
h[0][1] += 1.5
p h
i = [[1, 2], [3, 4].dup]
i[1][1] += 1.5
p i
j = [[1, 2], (Object.new; [3, 4])]
j[1][1] += 1.5
p j
t = [3, 4]
k = [[1, 2], t]
k[1][1] += Rational(1, 2)
p k
l = Array.new(2) { [0, 0] }
l[1][1] -= Rational(1, 2)
p l
m = Array.new(2) { [0, 0] }
m[0][1] = 0.5
p m
n = Array.new(2, [0, 0])
n[0][1] += 0.5
p n
o = (1..2).map { Array.new(2, 0) }
o[1][0] *= 1.5
p o
q = Array.new(2) { [0, 0] }
q[0][1] += 1
p q
