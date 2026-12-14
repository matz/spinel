# Kernel#Rational of two operands whose quotient leaves sp_int: under
# --int-overflow=promote the big Rational, as CRuby answers; in the
# other modes the RangeError (rescued here, so the default run is clean).
big = "9223372036854775808"
m = "9223372036854775807"
# The largest sp_int of the target, with no literal past 32 bits, so the
# file compiles for a 32-bit target too; each case below prints an
# answer that is the same on either width.
half = 1 << (1.size * 8 - 2)
mx = half - 1 + half
def show
  p yield
rescue RangeError => e
  p e.class
end
show { Rational(big, 3) }
show { Rational(3, big) }
show { Rational(m, "1/2") }
show { Rational(big, 1.5) }
show { Rational(mx, 0.5) - mx - mx }
show { Rational(mx, 1r/2) - mx - mx }
show { Rational(1r/mx, 2) * mx * 2 }
show { Rational(ARGV.empty? ? m : 1.5, 1r/2) }
show { Rational(big, 3).numerator + 1 }
show { Rational(6, "4") }
