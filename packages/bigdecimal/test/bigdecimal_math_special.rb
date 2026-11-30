# bigdecimal/math (erf, erfc, gamma and lgamma), against bigdecimal 4.0.1's own.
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
p [BigMath.erf(b["0.5"], 20), BigMath.erf(b["-1"], 15), BigMath.erfc(b["0.5"], 20), BigMath.erfc(b["2"], 15), BigMath.erf(b["0"], 10)]
p [BigMath.erf(b["10"], 15), BigMath.erfc(b["10"], 15), BigMath.erf(BigDecimal::INFINITY, 10), BigMath.erfc(-BigDecimal::INFINITY, 10)]
p [BigMath.gamma(b["5"], 15), BigMath.gamma(b["0.5"], 20), BigMath.gamma(b["-1.5"], 15), BigMath.gamma(b["7.3"], 15)]
p [BigMath.lgamma(b["5"], 15), BigMath.lgamma(b["0.5"], 15), BigMath.lgamma(b["-1.5"], 15), BigMath.lgamma(b["-2.5"], 15), BigMath.lgamma(b["0"], 10)]
