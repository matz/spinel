# to_s(fmt): "F" plain notation, "+" and " " for positive values, digit
# grouping ("3F", "5", an Integer), the format parser's leniency, and the
# special values, which take no grouping.
require "bigdecimal"

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

fmts = ["", "F", "E", "+", " ", "3F", "+F", " F", "5", "+3F", "3", "+E", "f", "e", "0F", "2E", "F3", "+ 3F", "_", "1F", "10F", " 4"]
%w[0 -0 1 -1 1234567.891 -0.000123456 1e20 123.456 0.5 100 1234.5678901234 -1234567890123.4567890123456789
   NaN Infinity -Infinity].each do |s|
  b = BigDecimal(s)
  puts s
  puts fmts.map { |f| "  #{f.inspect} => #{b.to_s(f).inspect}" }.join("\n")
end

b = BigDecimal("1234567.891")
p [b.to_s, b.to_s(3), b.to_s(1), b.to_s(4.9), b.inspect]
p [BigDecimal("-1234567890123.45678901234567890").to_s("5F"),
   BigDecimal("1234567890123.45678901234567890").to_s("+8F"),
   BigDecimal("1234567890123.45678901234567890").to_s(" F")]
p ["#{BigDecimal("2.5")}", BigDecimal("-7").to_s("F") + "!", BigDecimal("0.001").to_s("F")]
show { b.to_s(0) }
show { b.to_s(-1) }
show { b.to_s(nil) }
show { b.to_s(:F) }
