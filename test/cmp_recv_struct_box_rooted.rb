# spinel: gc-stress
# A comparison whose receiver is a call returning a new poly value, beside
# a Rational, Complex or Range argument: the argument's box is a new cell,
# and its allocation collected the receiver's answer. The receiver is held
# in a rooted temp first, for each comparison operator and <=>.
def nx(x) = x + Rational(1, 7)
nx(1)
def m(f) = f ? Rational(1, 3) : nil
def gr(n) = (n..4)
gr(1)
a = Rational(1, 3)
b = Rational(1, 2)
c = Complex(1, 2)
g = (1..4)
i = 0
x = []
while i < 30
  x = [nx(b) >= a, nx(b) > a, nx(b) <= a, nx(b) < a, nx(b) == a, nx(b) != a,
       (m(true) <=> b), (nx(a) <=> b), nx(c) == c, nx(b).eql?(b), nx(b).equal?(a),
       gr(1) == g]
  i += 1
end
p x
# a typed receiver (an Array, a Hash, a String) beside the argument's box
ar = [1]
hs = {x: 1}
st = "x"
p ar.eql?(g), ar == g, hs.eql?(g), hs == g, st == g, st.eql?(g)
