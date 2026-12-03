# Complex#<=> on a receiver held in a value of more than one type, and a
# real number's <=> with a Complex: the real parts compare when neither
# side has an imaginary part, nil otherwise.

c = Complex(5)
x = c
x = nil if ARGV.size > 99
p(x <=> Complex(2))
p(x <=> 2)
p(x <=> 7.5)
p(x <=> Rational(11, 2))
p(x <=> 2**70)
p(x <=> Complex(5))
p(x <=> Complex(5, 1))
p(x <=> "a")
p(x <=> nil)
p(x <=> Float::NAN)

y = Complex(1, 1)
y = nil if ARGV.size > 99
p(y <=> Complex(1, 1))
p(y <=> 1)

# a real receiver held widened, against a Complex
n = 2
n = nil if ARGV.size > 99
p(n <=> Complex(5))
p(n <=> Complex(5, 1))
f = 9.5
f = nil if ARGV.size > 99
p(f <=> Complex(5))

# the typed forms
p(Complex(5) <=> Rational(1, 2))
p(Complex(5) <=> 2**70)
p(Complex(5.0) <=> Float::NAN)
p(Complex(5, 0.0) <=> 2)
p(Complex(5) <=> :a)
p(2 <=> Complex(5))
p(2.5 <=> Complex(5))
p(Rational(1, 2) <=> Complex(5))
p(2**70 <=> Complex(5))
p(2 <=> Complex(5, 1))

# a mixed Array sorts through <=>
p([Complex(3), Complex(1), 2].sort)
p([Complex(3), 1.5, Rational(5, 2)].max)
