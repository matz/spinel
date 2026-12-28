require "bigdecimal"

# _dump and _load: the digits that CRuby has room for, a colon and to_s
%w[0 -0 1 1.5 12.50 123456789 1234567890 123456789.123456789 0.000001 1e100
   -1.23456789012345678901234567890 NaN Infinity -Infinity].each do |s|
  b = BigDecimal(s)
  d = b._dump
  puts "#{s} #{d} #{BigDecimal._load(d)}"
end
puts (BigDecimal("1") / 3)._dump
puts BigDecimal("1.50")._dump(1)
puts BigDecimal._load("18:0.15e1") == BigDecimal("1.5")

begin
  BigDecimal._load("1.5")
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
begin
  BigDecimal._load("18:x")
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
