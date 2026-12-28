require "bigdecimal"

# a prepended to_s changes no dump
module Plain
  def to_s(*) = "2.0"
end
BigDecimal.prepend(Plain)

x = BigDecimal("-1234567890.000000001")
puts x.to_s
puts x._dump
puts BigDecimal._load(x._dump) == x
puts Marshal.dump([x, x]).include?("2.0")
a, b = Marshal.load(Marshal.dump([x, x]))
puts a == x, a.equal?(b)
