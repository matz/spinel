# Kernel#Rational of two operands whose quotient leaves sp_int: under
# --int-overflow=promote the big Rational, as CRuby answers; in the
# other modes the RangeError (rescued here, so the default run is clean).
big = "9223372036854775808"
m = "9223372036854775807"
def show
  p yield
rescue RangeError => e
  p e.class
end
show { Rational(big, 3) }
show { Rational(3, big) }
show { Rational(m, "1/2") }
show { Rational(big, 1.5) }
show { Rational(9223372036854775807, 0.5) }
show { Rational(9223372036854775807, 1r/2) }
show { Rational(1r/9223372036854775807, 2) }
show { Rational(ARGV.empty? ? m : 1.5, 1r/2) }
show { Rational(big, 3).numerator + 1 }
show { Rational(6, "4") }
