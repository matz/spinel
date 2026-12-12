# Kernel#Rational with two operands: a non-finite Float in either is
# FloatDomainError before an operand that is no number is TypeError
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { Rational(Float::INFINITY, :x) }
puts t { Rational(:x, Float::INFINITY) }
puts t { Rational(-Float::INFINITY, :x) }
puts t { Rational(Float::NAN, :x) }
puts t { Rational(:x, Float::NAN) }
puts t { Rational(Float::INFINITY, [1]) }
puts t { Rational(Float::NAN, Float::INFINITY) }
puts t { Rational(1.5, :x) }
[Float::INFINITY, -Float::INFINITY, Float::NAN, 2.5, :x].each do |x|
  puts "#{t { Rational(x, :y) }} | #{t { Rational(:y, x) }}"
end
