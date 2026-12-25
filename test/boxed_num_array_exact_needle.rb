# A boxed Integer or Float Array finds and deletes a Rational, a Complex or
# a Bignum by ==, as a typed one does.
ia = [[1, 2, 3], nil][0]
fa = [[1.0, 2.0, 2.0**70], nil][0]
p ia.include?(Complex(2, 0)), ia.member?(Complex(2, 0)), fa.include?(Complex(2, 0))
p ia.include?(Complex(2, 1)), fa.include?(2r)
b = ia.dup
p b.delete(2r), b
b = ia.dup
p b.delete(Complex(3, 0)), b
b = ia.dup
p b.delete(5r), b
c = fa.dup
p c.delete(2r), c
c = fa.dup
p c.delete(2**70), c
c = fa.dup
p c.delete(Complex(1, 0)), c
