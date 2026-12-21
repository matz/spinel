# Rational(0) to a fractional Rational power went through Float
# arithmetic: Infinity for a negative exponent where CRuby raises
# ZeroDivisionError, and 0.0 for a positive one where CRuby keeps the
# Rational zero. Complex.rectangular and .polar given a Symbol built a
# Complex of zeros, or named the Float conversion, where CRuby raises
# TypeError "not a real".
def t; yield; rescue => e; "#{e.class}: #{e.message}"; end
p t { Rational(0, 1) ** Rational(-3, 2) }, t { Rational(0, 1) ** Rational(3, 2) }, t { Rational(0, 1) ** Rational(0, 1) }
p t { 0 ** Rational(-1, 2) }, t { 0 ** Rational(1, 2) }, t { Rational(0, 1) ** -2 }, t { Rational(4, 1) ** Rational(-1, 2) }
p t { Rational(0) ** -1.5 }, t { Rational(2, 3) ** Rational(2, 1) }
p t { Complex.rectangular(:sym) }, t { Complex.rectangular(0, :sym) }, t { Complex.rect(:a) }
p t { Complex.polar(:sym) }, t { Complex.polar(1, :sym) }, t { Complex.rectangular("1") }, t { Complex.rectangular(1, "2") }
x = [1, :sym].last
y = [1, :sym].first
p t { Complex.rectangular(x) }, t { Complex.rectangular(1, x) }, t { Complex.rectangular(x, 1) }, t { Complex.polar(x, 1) }
p t { Complex.rectangular(y) }, t { Complex.rectangular(y, y) }, t { Complex.polar(y, 0) }
p t { Complex.rectangular(1, 2) }, t { Complex.rectangular(1.5) }, t { Complex.polar(2, 0) }
