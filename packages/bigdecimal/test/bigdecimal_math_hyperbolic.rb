# bigdecimal/math (the hyperbolic and logarithmic functions, and arguments far from zero), against bigdecimal 4.0.1's own.
# (bigdecimal_math is split in four to keep each well within the test
# runner's 10 s of CPU at -O0.)
require "bigdecimal/math"


def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

b = ->(s) { BigDecimal(s) }
p [BigMath.sinh(b["1"], 20), BigMath.cosh(b["1"], 20), BigMath.tanh(b["1"], 20), BigMath.sinh(b["-0.001"], 15), BigMath.tanh(BigDecimal::INFINITY, 10)]
p [BigMath.asinh(b["1"], 20), BigMath.acosh(b["2"], 20), BigMath.atanh(b["0.5"], 20), BigMath.asinh(b["-2"], 15)]
p [BigMath.log2(b["8"], 15), BigMath.log2(b["3"], 20), BigMath.log10(b["1000"], 15), BigMath.log10(b["2"], 20), BigMath.log1p(b["0.001"], 15)]
p [BigMath.expm1(b["0.001"], 15), BigMath.expm1(b["-5"], 15), BigMath.expm1(b["3"], 15), BigMath.expm1(-BigDecimal::INFINITY, 10)]
# far from zero: e and 1 / e are exponents apart; huge negative expm1; a Float exponent
p [BigMath.sinh(b["1e9"], 15), BigMath.cosh(b["-1e9"], 15), BigMath.tanh(b["1e9"], 15), BigMath.tanh(b["-50"], 20), BigMath.sinh(b["60"], 20)]
p [BigMath.expm1(b["-1e400"], 15), BigMath.expm1(b["-40"], 20), BigMath.ldexp(b["0.01"], 1.5), BigMath.ldexp(b["0.01"], 2)]
