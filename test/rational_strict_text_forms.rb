# spinel: int64
# Kernel#Rational's text: a denominator of the numerator's form, an exponent
# past an int on a zero, a Complex component that is no number with exception: false,
# and a conversion the text's own expression runs
def t
  p yield
rescue => e
  p [e.class, e.message]
end
off = [false, 1][0]
t { Complex(true, 1, exception: false) }
t { Complex(true, 1, exception: off) }
t { Complex(nil, 1, exception: false) }
t { Complex(1, nil, exception: off) }
t { Complex(Object.new, 1, exception: off) }
t { Complex(1, 2, exception: off) }

s = ["1/2.5", 1][0]
t { Rational(s) }
t { Rational("1/2.5") }
t { Rational(["1/2e1", 1][0]) }
t { Rational("1/2e1") }
t { Rational(["1.5/2", 1][0]) }
t { Rational(["-3e-2/4", 1][0]) }
t { Rational("1/0.0") }
t { Rational(["0e1000000000000000000", 1][0]) }
t { Rational("0e1000000000000000000") }
t { Rational(["x", 1][0]) }
t { Rational("1/x") }

def text
  Rational(["1/0", 1][0])
  "2"
end
t { Rational(text, exception: false) }
def text2
  Rational("1/0")
  "2"
end
t { Rational(text2, exception: false) }
def ctext
  Complex("1+")
  "2"
end
t { Complex(ctext, exception: false) }
t { Rational("1/0", exception: false) }
