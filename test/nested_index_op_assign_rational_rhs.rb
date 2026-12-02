# An op-assign into a row of an Integer table whose value reads the table
# (`a[1][1] -= a[0][1] * q`) stores the Rational, Float or Complex the
# operation answers, and the row widens to hold it.
q = Rational(3, 1)
a = [[1, 2], [3, 4]]
a[1][1] -= a[0][1] * q
p a

b = [[1, 2], [3, 4]]
b[1][0] += b[0][1] * 1.5
p b

c = [[1, 2], [3, 4]]
c[0][1] *= c[1][0] * Complex(0, 1)
p c

d = [[1, 2], [3, 4]]
2.times { |i| 2.times { |j| d[i][j] *= d[0][0] * Rational(1, 2) } }
p d

def sub_row(m, q)
  m[1][1] -= m[0][1] * q
  m
end
p sub_row([[1, 2], [3, 4]], Rational(1, 3))

e = [[1, 2], [3, 4]]
e[1][1] -= e[0][1] * 2
p e
