# An Integer or Float variable op-assigned a Rational or a Complex, and a Rational one a wider number
a = 2
a += Rational(1, 3)
p a
a = 2
a -= 1r/3
a *= 1r/2
p a
a = 5
a /= 2r
p a
a = 4
a **= 1r/2
p a
a = 2
a %= 3r/4
p a
a = 2
a += Complex(1, 2)
p a
a = 1.5
a += Complex(1, 2)
p a
a = 1.5
a += 1r/2
p a
a = 1r
a += 1.5
p a
a = 1r
a += Complex(1, 2)
p a
a = 1r
a += 2
p a
a = 2**64
a += 1r/3
p a
t = 0
3.times { t += 1r/2 }
p t
def total(xs)
  t = 0
  xs.each { |x| t += x }
  t
end
p total([1r, 2r]), total([1, 2])
x = (b = 2; b += 1r/2)
p x, b
$g = 2
$g += 1r/3
p $g
class C
  @@v = 2
  @@v += 1r/3
  p @@v
end
i = 0
i += 1r while i < 2
p i
