# spinel: int64
# Kernel#Rational reads its two operands in order: when both readings
# raise, the first operand's is the error
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { Rational(Float::NAN, Float::INFINITY) }
puts t { Rational(Float::INFINITY, Float::NAN) }
puts t { Rational("a", "b") }
puts t { Rational("a", Float::NAN) }
puts t { Rational(Float::NAN, "a") }
puts t { Rational(Complex(Float::NAN), Float::INFINITY) }
puts t { Rational("a", 10**30) }
puts t { Rational(10**30, "b") }
puts t { Rational("3", 10**30) }
