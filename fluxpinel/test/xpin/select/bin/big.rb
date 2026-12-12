# A program that spinel refuses with its own Integer, and compiles with the
# Integer of the interpreter (--int-overflow promote). The refusal names
# the power of the Rational to 2**64 (test/reject/rational_pow_bignum.rb
# of spinel). The program has no place for the interpreter.
def big
  2**64
end

p Rational(1, 1)**big
