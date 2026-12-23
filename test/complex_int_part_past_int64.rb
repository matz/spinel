# spinel: int64
# spinel: not-cruby -- a Complex part past sp_int raises RangeError, as an Integer past it does under the default overflow policy
# An Integer or Rational part of a Complex is held exactly in sp_int; a
# part the arithmetic carries past it raises RangeError, where CRuby has a
# Bignum part. It never comes back as a Float that holds it.
def try
  p yield
rescue RangeError => e
  p [e.class, e.message]
end
m = ARGV.size + 2**62
try { Complex(m, 1) * 2 }
try { Complex(m, 1) * 4 }
try { Complex(1, m) * 4 }
try { Complex(-m, 0) * 2 }
try { Complex(-m, 0) * 4 }
try { (Complex(m, 0) * 4).real }
try { [Complex(m, 0), 1].first * [4, 1].first }
try { 4 * Complex(1, m) }
try { Complex(2, 0) ** 64 }
try { Complex(2, 0) ** 62 }
try { Complex(1, 1) ** 130 }
try { Complex(m, m) + Complex(m, m) }
try { Complex(m, 0) - Complex(-m, 0) }
try { -Complex(-(2**62) - 2**62 + ARGV.size, 0) }
try { Complex(Rational(1, m), 1) * Complex(Rational(1, 4), 0) }
try { Complex(Rational(1, 3), 0) ** 60 }
big = [2**64, "s"].first
try { Complex(1, 2) * big }
try { big * Complex(1, 2) }
try { big * Complex(1.0, 2) }
try { Complex(1.0, 2.0) * big }
try { Complex(0, 2.0) * big }
try { Complex(2**32, 0) }
try { Complex(2**31, 3).real.class }
try { 1000000000000000000000000000000ri }
try { 12345678901234567890123i }
try { [2**70, "s"].first.to_c }
try { Complex(2, 0) ** 1024 }
b70 = [2**70, "s"].first
q70 = [Rational(2**70, 3), "s"].first
c12 = [Complex(1, 2), "s"].first
try { b70 / c12 }
try { c12 / b70 }
try { q70 / c12 }
try { c12 / q70 }
try { c12.quo(q70) }
try { Complex(1.0, 2) * 2**70 }
try { Complex(1.0, 2.0) * 2**70 }
try { Complex(1.0, 2.0) / 2**70 }
try { Complex(0, 2.0) * 2**70 }
try { Complex(1, 2) + 2**70 }
try { Complex(1, 2) - 2**70 }
