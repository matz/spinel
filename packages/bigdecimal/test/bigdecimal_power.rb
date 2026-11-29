# ** and power (exact for an Integer exponent, through exp and log for
# any other), sqrt, BigMath.log and BigMath.exp, with their special values
# and errors.
require "bigdecimal"

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

two = BigDecimal(2)
h = BigDecimal("1.5")

# an Integer exponent: exact, a negative one through /
p [two ** 10, h ** 3, h ** 0, h ** 1, h ** -1, h ** -2, two ** -3, BigDecimal(3) ** -1]
p [BigDecimal("-2") ** 3, BigDecimal("-2") ** -3, BigDecimal("-2") ** 4, BigDecimal("0.1") ** 20, BigDecimal(3) ** 50]
p [BigDecimal("1.0000000001") ** 10, (BigDecimal(1) / 3) ** 3, two ** 2.0, two ** BigDecimal(3), two ** BigDecimal("-2")]
p [two.power(10), h.power(3, 2), BigDecimal(3).power(-1, 5), two.power(0, 3), BigDecimal("1.23456").power(5, 8)]

# zeros, infinities, NaN
p [BigDecimal(0) ** 2, BigDecimal(0) ** 0, BigDecimal(0) ** -1, BigDecimal("-0") ** 3, BigDecimal("-0") ** -1,
   BigDecimal("-0") ** -2, BigDecimal("-0") ** 2]
p [BigDecimal("NaN") ** 2, BigDecimal("NaN") ** 0, BigDecimal("Infinity") ** 2, BigDecimal("Infinity") ** -1,
   BigDecimal("-Infinity") ** 3, BigDecimal("-Infinity") ** 2, BigDecimal("Infinity") ** 0, BigDecimal("-Infinity") ** -3]
inf = BigDecimal("Infinity")
p [two ** inf, two ** -inf, BigDecimal("0.5") ** inf, BigDecimal("0.5") ** -inf, BigDecimal(1) ** inf,
   BigDecimal("-0.5") ** inf, BigDecimal(-2) ** -inf]
show { BigDecimal(-2) ** inf }
show { BigDecimal(-2) ** 0.5 }
show { two.power(2, -1) }
show { two ** nil }

# a fractional exponent: exp(y * log(x))
p [two ** 0.5, two ** BigDecimal("0.5"), two ** Rational(1, 2), BigDecimal(10) ** BigDecimal("0.3")]
p [two.power(BigDecimal("0.5"), 20), BigDecimal(3).power(BigDecimal("1.5"), 10), BigDecimal("0.5") ** BigDecimal("-0.5")]

# sqrt to at least n digits
p [two.sqrt(10), two.sqrt(0), BigDecimal(16).sqrt(5), BigDecimal("0.25").sqrt(3), two.sqrt(1), two.sqrt(30)]
p [BigDecimal("1e-10").sqrt(10), BigDecimal("123456789.123").sqrt(15), two.sqrt(2), BigDecimal(10).sqrt(3),
   BigDecimal("0.0002").sqrt(12)]
p [BigDecimal(0).sqrt(5), BigDecimal("-0").sqrt(5), inf.sqrt(5)]
show { BigDecimal(-2).sqrt(5) }
show { BigDecimal("NaN").sqrt(5) }
show { BigDecimal("-Infinity").sqrt(5) }
show { two.sqrt(-1) }

# BigMath.log and BigMath.exp
p [BigMath.log(two, 20), BigMath.log(BigDecimal(10), 25), BigMath.log(BigDecimal("0.5"), 15), BigMath.log(BigDecimal("1e50"), 20)]
p [BigMath.log(BigDecimal(1), 10), BigMath.log(BigDecimal(0), 10), BigMath.log(inf, 10), BigMath.log(BigDecimal("NaN"), 10), BigMath.log(3, 12)]
p [BigMath.exp(BigDecimal(1), 20), BigMath.exp(BigDecimal(-1), 20), BigMath.exp(BigDecimal("0.5"), 15), BigMath.exp(BigDecimal(10), 20)]
p [BigMath.exp(BigDecimal(0), 10), BigMath.exp(inf, 10), BigMath.exp(-inf, 10), BigMath.exp(BigDecimal("NaN"), 10), BigMath.exp(2, 12)]
show { BigMath.log(BigDecimal(-1), 10) }
show { BigMath.log(two, 0) }
show { BigMath.exp(two, -1) }
