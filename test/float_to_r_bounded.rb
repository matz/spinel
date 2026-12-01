# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- CRuby answers a Bignum Rational; outside --int-overflow=promote spinel's small Rational does not promote and raises RangeError, as its other operations past the word do
# A Float's exact rational value where its terms fit, as CRuby answers; a
# Float#to_r whose exact denominator does not fit 64 bits raises RangeError
# instead of answering a nearby fraction (1.0e-23 read 0). Under
# --int-overflow=promote it is a Bignum's Rational
# (test/promote_float_to_r_exact.rb).
def t
  yield
rescue RangeError => e
  "RangeError: #{e.message}"
end
p 0.5.to_r, 0.375.to_r, -0.75.to_r, 3.0.to_r
p t { 1.0e-23.to_r }
p t { 1.0e-5.to_r }
p 0.1.to_r, 1.5.to_r
x = [1.0e-23, 0.5][1]
p x.to_r
