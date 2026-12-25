# An Integer or Float Array searched for a number of another class that ==
# can still find: a Complex with a zero imaginary part, a Rational, a
# Bignum. include?, index, count and delete compare by ==, as CRuby's do.

ia = [1, 2, 3]
fa = [1.0, 2.0]
c = Complex(2, 0)
p ia.include?(c)
p ia.index(c)
p ia.member?(c)
p ia.find_index(c)
p fa.include?(c)
p fa.index(Complex(2.0, 0))
p fa.include?(Complex(2, 1))
p fa.count(c)
p fa.count(2r)
p fa.count(3r)
p [2.0**70, 1.0].count(2**70)
p fa.dup.delete(c)
p fa.dup.delete(2r)
p fa.dup.delete(5r)
b = [1.0, 2.0**70]
b.delete(2**70)
p b
d = fa.dup
d.delete(Complex(1, 0))
p d
