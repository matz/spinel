# == between a String or a Bignum and a Rational answers false or compares
# by value instead of a compile refusal, and a Bignum <=> a Rational
# compares by value instead of raising TypeError, in both orders.
r = Rational(1, 3)
st = "x"
i = 5
b = 2**70
p st == r, "#{i}" == r, b == r, r == st, r == b
p st != r, b != r
p st == Complex(1, 2), Complex(1, 2) == st, 1.5 == st, st == 1.5
p b <=> r, r <=> b, b <=> Rational(2**62, 1), Rational(2**62, 1) <=> b
p b < r, b > r, b <= r, b >= r, r < b, r > b, r <= b, r >= b
p b == Rational(-1, 3), -b < r, r > -b, (-b) <=> r
p 3 == r, 3 <=> r, r <=> st, b <=> 1.5, b <=> st
p b.eql?(r), r.eql?(b), st.eql?(r), r.eql?(st)
p b.eql?(Complex(1, 2)), b.eql?(1.5), b.eql?(2**70), b.eql?(2**71), b.eql?(5), 5.eql?(b)
# a nilable Integer's nil against a Bignum in eql?
def matches(x) = x.eql?(2**70)
def rev(x) = (2**70).eql?(x)
p matches(5), matches(nil), rev(5), rev(nil)
# === and case/when between a Bignum and a Rational
p b === r, r === b, b === Rational(-1, 3)
case b
when r then p :rational
else p :other
end
case r
when b then p :bignum
else p :other
end
