# bigdecimal/math: BigMath's constants, roots, trigonometric, hyperbolic,
# logarithmic and special functions, against bigdecimal 4.0.1's own.
require "bigdecimal/math"

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

b = ->(s) { BigDecimal(s) }
p [BigMath.PI(10), BigMath.PI(30), BigMath.E(10), BigMath.E(25)]
p [BigMath.sqrt(b["2"], 20), BigMath.cbrt(b["2"], 20), BigMath.cbrt(b["-27"], 10), BigMath.hypot(b["3"], b["4"], 10), BigMath.sqrt(2, 10)]
p [BigMath.sin(b["1"], 20), BigMath.cos(b["1"], 20), BigMath.tan(b["1"], 20), BigMath.sin(b["0"], 10), BigMath.cos(b["0"], 10)]
p [BigMath.sin(b["10"], 15), BigMath.cos(b["-10"], 15), BigMath.sin(b["3.14159265358979"], 12), BigMath.sin(b["0.5"], 15)]
p [BigMath.asin(b["0.5"], 15), BigMath.acos(b["0.5"], 15), BigMath.acos(b["-0.5"], 15), BigMath.asin(b["1"], 15), BigMath.acos(b["0"], 15)]
p [BigMath.atan(b["1"], 20), BigMath.atan(b["0.3"], 20), BigMath.atan(b["-7"], 20), BigMath.atan(BigDecimal::INFINITY, 10)]
p [BigMath.atan2(b["1"], b["1"], 15), BigMath.atan2(b["1"], b["-1"], 15), BigMath.atan2(b["-1"], b["-1"], 15), BigMath.atan2(b["0"], b["-1"], 15), BigMath.atan2(b["0"], b["1"], 15)]
p [BigMath.sinh(b["1"], 20), BigMath.cosh(b["1"], 20), BigMath.tanh(b["1"], 20), BigMath.sinh(b["-0.001"], 15), BigMath.tanh(BigDecimal::INFINITY, 10)]
p [BigMath.asinh(b["1"], 20), BigMath.acosh(b["2"], 20), BigMath.atanh(b["0.5"], 20), BigMath.asinh(b["-2"], 15)]
p [BigMath.log2(b["8"], 15), BigMath.log2(b["3"], 20), BigMath.log10(b["1000"], 15), BigMath.log10(b["2"], 20), BigMath.log1p(b["0.001"], 15)]
p [BigMath.expm1(b["0.001"], 15), BigMath.expm1(b["-5"], 15), BigMath.expm1(b["3"], 15), BigMath.expm1(-BigDecimal::INFINITY, 10)]
p [BigMath.erf(b["0.5"], 20), BigMath.erf(b["-1"], 15), BigMath.erfc(b["0.5"], 20), BigMath.erfc(b["2"], 15), BigMath.erf(b["0"], 10)]
p [BigMath.erf(b["10"], 15), BigMath.erfc(b["10"], 15), BigMath.erf(BigDecimal::INFINITY, 10), BigMath.erfc(-BigDecimal::INFINITY, 10)]
p [BigMath.gamma(b["5"], 15), BigMath.gamma(b["0.5"], 20), BigMath.gamma(b["-1.5"], 15), BigMath.gamma(b["7.3"], 15)]
p [BigMath.lgamma(b["5"], 15), BigMath.lgamma(b["0.5"], 15), BigMath.lgamma(b["-1.5"], 15), BigMath.lgamma(b["-2.5"], 15), BigMath.lgamma(b["0"], 10)]
p [BigMath.frexp(b["123.45"]), BigMath.frexp(b["-0.00123"]), BigMath.ldexp(b["0.12345"], 3), BigMath.frexp(BigDecimal::NAN)]
p [BigMath.sin(BigDecimal::NAN, 10), BigMath.cos(BigDecimal::INFINITY, 10), BigMath.sinh(BigDecimal::INFINITY, 10), BigMath.cosh(-BigDecimal::INFINITY, 10)]
# far from zero: e and 1 / e are exponents apart; huge negative expm1; a Float exponent
p [BigMath.sinh(b["1e9"], 15), BigMath.cosh(b["-1e9"], 15), BigMath.tanh(b["1e9"], 15), BigMath.tanh(b["-50"], 20), BigMath.sinh(b["60"], 20)]
p [BigMath.expm1(b["-1e400"], 15), BigMath.expm1(b["-40"], 20), BigMath.ldexp(b["0.01"], 1.5), BigMath.ldexp(b["0.01"], 2)]
show { BigMath.ldexp(b["0.01"], "1") }
show { BigMath.asin(b["2"], 10) }
show { BigMath.acosh(b["0.5"], 10) }
show { BigMath.atanh(b["1.5"], 10) }
show { BigMath.log1p(b["-2"], 10) }
show { BigMath.gamma(b["-2"], 10) }
show { BigMath.PI(0) }
show { BigMath.sin(b["1"], -1) }
