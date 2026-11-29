# bigdecimal/util's to_d family and to_digits, BigDecimal() with digits
# and exception: false, CRuby's strict String parse and its loose one
# (String#to_d), and a Float's conversion: the shortest decimal kept to 16
# digits, or rounded to the digits given.
require "bigdecimal/util"

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

p [1.to_d, (2**40).to_d, -5.to_d, 0.to_d, nil.to_d]
p [0.1.to_d, 0.1.to_d(5), 1.0.to_d, (1.0 / 3).to_d, (1.0 / 3).to_d(3), -0.0.to_d, Float::NAN.to_d, Float::INFINITY.to_d,
   1e20.to_d, 1.5e-20.to_d, 123.456.to_d(2), 0.1.to_d(0)]
show { 0.1.to_d(17) }
show { 0.1.to_d(-1) }

# a Float: the shortest decimal truncated to 16 digits; with digits, rounded (ties to even)
p [BigDecimal(0.1 + 0.2), BigDecimal(1.0000000000000002), BigDecimal(123456789.12345679), BigDecimal(5e-324),
   BigDecimal(1.7976931348623157e308)]
p [BigDecimal(1) + (0.1 + 0.2), BigDecimal(1) * 1.0000000000000002, BigDecimal(0.1 + 0.2, 16), BigDecimal(0.1 + 0.2, 15)]
p [BigDecimal(0.1, 16), BigDecimal(2.5, 1), BigDecimal(3.5, 1), BigDecimal(0.125, 2), BigDecimal(1.23456, 0), BigDecimal(2.0 / 3, 5)]

# BigDecimal(v, digits): Integer, String and BigDecimal are whole; a Rational needs digits
p [BigDecimal(Rational(1, 3), 10), BigDecimal(5, 3), BigDecimal(123456, 3), BigDecimal("1.23456", 3),
   BigDecimal(BigDecimal("1.23456"), 3), Rational(1, 3).to_d(5), Rational(1, 4).to_d, Rational(1, 3).to_d, Rational(-22, 7).to_d(10)]
show { BigDecimal(Rational(1, 3)) }
show { BigDecimal("1.5", -1) }
show { Rational(1, 3).to_d(-1) }
show { BigDecimal(nil) }
show { BigDecimal(true) }
show { BigDecimal(:a) }
show { BigDecimal([]) }
p [BigDecimal("x", exception: false), BigDecimal(nil, exception: false), BigDecimal(1.5, exception: false),
   BigDecimal(Rational(1, 3), exception: false), BigDecimal(0.1, 20, exception: false), BigDecimal("12", exception: false)]

# the strict parse
%w[#12 1d3 1D-2 1_ 1_000 1__0 1_.5 1._5 1.5_ 1e1_0 1e_10 1e+ + . 1. .5 -.5e-1 _1 1e 0x1A 1.2.3 Inf nan -NaN].each do |s|
  begin
    p [s, BigDecimal(s)]
  rescue ArgumentError => e
    p [s, e.message]
  end
end
[" 1 ", "NaN x", "Infinity ", "\t-Infinity\n", "1 2", " -0 "].each do |s|
  begin
    p [s, BigDecimal(s)]
  rescue ArgumentError => e
    p [s, e.message]
  end
end

# the loose one
p ["1.5", "abc", "1.5abc", " 12 ", "1_000", "1__000", "-0", "Infinity", "NaN", "1e5", "1e", ".5", "5.", "-.5",
   "1e5x", "0x1A", "", "  -3.14e-2xyz", "+7", "1.2.3", "_1", "1_", "1e_5", "Infinityx", " Infinity",
   "-Infinity", "-abc", "-", "-_1", "#12", "1d3", "1 2", "1.5 e3"].map(&:to_d)
p [BigDecimal.interpret_loosely("2.5kg"), BigDecimal.interpret_loosely("kg")]

# to_digits and to_d
p [BigDecimal("1.5").to_digits, BigDecimal("-0.000123").to_digits, BigDecimal("1e20").to_digits, BigDecimal("NaN").to_digits,
   BigDecimal("-0").to_digits, BigDecimal("Infinity").to_digits, BigDecimal("12345.6789").to_digits, BigDecimal("-7").to_digits,
   BigDecimal("-0.5").to_digits, BigDecimal("-12.5").to_digits, BigDecimal("123456789012345678901.5").to_digits]
b = BigDecimal("1.5")
p [b.to_d.equal?(b), b.to_d]
