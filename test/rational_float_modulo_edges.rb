# A Rational's %, modulo, divmod and div by a Float are CRuby's
# Numeric forms: x - y * x.div(y), where x.div(y) floors x / y. An
# infinite divisor makes % NaN (inf * 0), a NaN one is the floor's
# FloatDomainError, and 0.0 is ZeroDivisionError; typed and boxed alike.
def t
  p yield
rescue => e
  p e.class
end
i = Float::INFINITY
n = Float::NAN
t { Rational(1, 2) % i }
t { Rational(1, 2) % -i }
t { Rational(1, 2).modulo(-i) }
t { Rational(1, 2).divmod(-i) }
t { Rational(-1, 2).divmod(i) }
t { Rational(1, 2).div(-i) }
t { Rational(1, 2) % n }
t { Rational(1, 2).modulo(n) }
t { Rational(1, 2).divmod(n) }
t { Rational(1, 2).div(n) }
t { Rational(1, 2) % 0.0 }
t { Rational(1, 2).divmod(0.0) }
t { Rational(1, 2) % 2.5 }
t { Rational(1, 2) % -2.5 }
t { Rational(-1, 2).modulo(2.5) }
t { Rational(7, 3).divmod(-2.5) }
t { Rational(0) % i }
xs = [Rational(1, 2), Rational(-1, 2), Rational(0), Rational(7, 3)]
ys = [i, -i, n, 2.5, -2.5, 0.0]
xs.each do |x|
  ys.each do |y|
    t { [x % y, x.modulo(y), x.divmod(y), x.div(y)] }
  end
end
b = [Rational(1, 2), "s"][ARGV.size]
c = [-i, "s"][ARGV.size]
t { b % c }
t { b.modulo(c) }
t { b.divmod(c) }
d = [n, "s"][ARGV.size]
t { b % d }
t { b.divmod(d) }
