# spinel: int64
# A negative power of an Integer whose Rational has terms past the word,
# and any negative power of a Bignum, is that Rational, as CRuby answers
# it; a power of zero is ZeroDivisionError. These raised "negative
# exponent" or "Rational out of sp_int range" as RangeErrors.
def pass(x) = x
def ex(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

pass(1)
ex(2)
t { (9223372036854775808) ** (-1) }
t { (-9223372036854775808) ** (-1) }
t { (-18446744073709551616) ** (-1) }
t { (18446744073709551616) ** (-2) }
t { pass(9223372036854775808) ** ex(-1) }
t { pass(-9223372036854775808) ** ex(-1) }
t { pass(-18446744073709551616) ** ex(-3) }
t { pass(2) ** ex(-1) }
t { pass(2) ** ex(-64) }
t { pass(0) ** ex(-1) }
t { pass(3) ** ex(2) }
t { pass(18446744073709551616) ** ex(2) }
t { (pass(9223372036854775808) ** ex(-1)).class }
