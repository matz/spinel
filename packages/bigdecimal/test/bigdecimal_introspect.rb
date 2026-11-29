# exponent, precision, scale, precision_scale, n_significant_digits, split,
# fix, frac, to_r, to_int, and hash / eql? (BigDecimals as Hash keys),
# across zeros, the special values, and magnitudes either side of one.
require "bigdecimal"

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

%w[0 -0 1 -1 10 100 0.1 0.01 10.5 123.456 -123.456 1e20 1.5e-20
   12345678901234567890.123 1000.000 0.000123 NaN Infinity -Infinity].each do |s|
  b = BigDecimal(s)
  p [s, b.exponent, b.precision, b.scale, b.precision_scale, b.n_significant_digits, b.split]
  p [b.fix, b.frac, b.fix.class, b.frac.class]
end

%w[0 -0 1 -1 10 0.1 0.01 10.5 123.456 -123.456 1000.000 0.000123 -7.25 NaN Infinity -Infinity].each do |s|
  b = BigDecimal(s)
  show { b.to_r }
  show { b.to_int }
end

p [BigDecimal("3.14").fix, BigDecimal("3.14").frac, BigDecimal("-3.14").fix, BigDecimal("-3.14").frac]
p [BigDecimal("-0.5").fix, BigDecimal("-0.5").frac, BigDecimal("5").frac, BigDecimal("-5").frac]
p [BigDecimal("1.23").to_r, BigDecimal("-1e3").to_r, BigDecimal("1e-3").to_r, BigDecimal("2.5").to_r.class]

# eql? is ==; equal values hash alike, so they are one Hash key
p [BigDecimal("1.0").eql?(BigDecimal("1")), BigDecimal("1").eql?(1), BigDecimal("1").eql?(BigDecimal("2"))]
p [BigDecimal("NaN").eql?(BigDecimal("NaN")), BigDecimal("-0").eql?(BigDecimal("0"))]
p [BigDecimal("1.0").hash == BigDecimal("1").hash, BigDecimal("0.10").hash == BigDecimal("0.1").hash,
   BigDecimal("NaN").hash == BigDecimal("NaN").hash, BigDecimal("1").hash == BigDecimal("2").hash]
h = {}
h[BigDecimal("1.50")] = "a"
h[BigDecimal("2")] = "b"
h[BigDecimal("1.5")] = "c"
p [h.size, h[BigDecimal("1.5")], h[BigDecimal("2.000")], h[BigDecimal("3")]]
p [BigDecimal("1.5"), BigDecimal("1.50"), BigDecimal("2"), BigDecimal("1.5")].uniq
