require "bigdecimal"

# a to_s of the program's own, in a reopened BigDecimal, changes no dump
class BigDecimal
  def to_s(*) = "2.0"
  def exponent = 99
end

x = BigDecimal("1.5")
puts x.to_s
puts x._dump
puts BigDecimal._load(x._dump) == x
puts Marshal.dump(x).include?("2.0")
puts Marshal.load(Marshal.dump(x)) == x
puts BigDecimal._load(":1.5") == x
class Text
  def to_str = "18:0.15e1"
end
puts BigDecimal._load(Text.new) == x
["", nil, true, 5, "1.5"].each do |s|
  BigDecimal._load(s)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
