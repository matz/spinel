# spinel: int64
# Kernel#Rational's text past an sp_int, under --int-overflow=promote: the
# denominator is read in the numerator's form, a fraction and an exponent
def t
  p yield
rescue => e
  p [e.class, e.message]
end
t { Rational("1/2e19") }
t { Rational("1/2.5000000000000000000000") }
t { Rational("1e20/1e19") }
t { Rational("100000000000000000000/2e1") }
t { Rational("-3.5e19/7_0") }
t { Rational(["1/2e19", 1][0]) }
t { Rational("1e400/0") }
t { Rational("1e400/0", exception: false) }
t { Rational("1/2e19", exception: false) }
t { Rational("1/0.00000000000000000000000000000000000000001") }
t { Rational("0/1e100001") }
t { Rational("-0.0e100001/1e100001") }
t { Rational("0/0e100001") }
