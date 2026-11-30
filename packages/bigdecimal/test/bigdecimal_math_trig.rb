# bigdecimal/math (BigMath constants, roots and the trigonometric functions), against bigdecimal 4.0.1's own.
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
p [BigMath.PI(10), BigMath.PI(30), BigMath.E(10), BigMath.E(25)]
p [BigMath.sqrt(b["2"], 20), BigMath.cbrt(b["2"], 20), BigMath.cbrt(b["-27"], 10), BigMath.hypot(b["3"], b["4"], 10), BigMath.sqrt(2, 10)]
p [BigMath.sin(b["1"], 20), BigMath.cos(b["1"], 20), BigMath.tan(b["1"], 20), BigMath.sin(b["0"], 10), BigMath.cos(b["0"], 10)]
p [BigMath.sin(b["10"], 15), BigMath.cos(b["-10"], 15), BigMath.sin(b["3.14159265358979"], 12), BigMath.sin(b["0.5"], 15)]
p [BigMath.asin(b["0.5"], 15), BigMath.acos(b["0.5"], 15), BigMath.acos(b["-0.5"], 15), BigMath.asin(b["1"], 15), BigMath.acos(b["0"], 15)]
p [BigMath.atan(b["1"], 20), BigMath.atan(b["0.3"], 20), BigMath.atan(b["-7"], 20), BigMath.atan(BigDecimal::INFINITY, 10)]
p [BigMath.atan2(b["1"], b["1"], 15), BigMath.atan2(b["1"], b["-1"], 15), BigMath.atan2(b["-1"], b["-1"], 15), BigMath.atan2(b["0"], b["-1"], 15), BigMath.atan2(b["0"], b["1"], 15)]
