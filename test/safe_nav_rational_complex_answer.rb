def as_c(v) = v&.to_c
p as_c(5)
p as_c(nil)
def as_r(v) = v&.to_r
p as_r(5)
p as_r(2.5)
x = 5
y = x&.to_r
p y
z = ARGV.size > 5 ? nil : 7
p z&.to_c
p z&.rationalize
f = 0.75
p f&.rationalize(Rational(1, 100))
p f&.to_c
c = Complex(1, 2)
p c&.conj
r = Rational(3, 4)
