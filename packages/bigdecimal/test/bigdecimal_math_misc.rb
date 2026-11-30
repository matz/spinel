# bigdecimal/math (frexp, ldexp, NaN and Infinity, and the argument errors), against bigdecimal 4.0.1's own.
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
p [BigMath.frexp(b["123.45"]), BigMath.frexp(b["-0.00123"]), BigMath.ldexp(b["0.12345"], 3), BigMath.frexp(BigDecimal::NAN)]
p [BigMath.sin(BigDecimal::NAN, 10), BigMath.cos(BigDecimal::INFINITY, 10), BigMath.sinh(BigDecimal::INFINITY, 10), BigMath.cosh(-BigDecimal::INFINITY, 10)]
show { BigMath.ldexp(b["0.01"], "1") }
show { BigMath.asin(b["2"], 10) }
show { BigMath.acosh(b["0.5"], 10) }
show { BigMath.atanh(b["1.5"], 10) }
show { BigMath.log1p(b["-2"], 10) }
show { BigMath.gamma(b["-2"], 10) }
show { BigMath.PI(0) }
show { BigMath.sin(b["1"], -1) }
