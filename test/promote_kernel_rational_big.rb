# spinel: int64
# Promote Float arguments and quotient overflow in Kernel#Rational
def wrap(x)
  [x, nil][0]
end

p Rational(wrap(0.1), wrap(86400))
p Rational(wrap(1e30))
p Rational(wrap(1e-20))
p Rational(wrap(1e30), wrap(86400))
p Rational(wrap(2**70), wrap(0.5))
r = Rational(3, 4)
p Rational(wrap(r)).equal?(r)
p Rational(wrap("100000000000000000000e-1_0"), wrap(1))
p Rational("100000000000000000000e-1_0", 1, exception: false)
p Rational(wrap("1/100000000000000000000e-1_0"))
