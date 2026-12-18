# spinel: int64
require "openssl"
BN = OpenSSL::BN
big = BN.new("123456789012345678901234567890123456789")
seven = BN.new(7)
minus_seventeen = BN.new(-17)
five = BN.new(5)

puts (seven + five).to_s
puts (seven + 3).to_s
puts (seven - 20).to_s
puts (big + big).to_s
puts (big - big).to_s
puts (big * big).to_s
puts (minus_seventeen * five).to_s
puts (big * -3).to_s

[[minus_seventeen, 5], [BN.new(17), -5], [minus_seventeen, -5], [big, 1000003], [seven, 9], [big, big]].each do |left, right|
  quotient, remainder = left / right
  puts "#{left} / #{right} = #{quotient} r #{remainder}"
  puts "#{left} % #{right} = #{left % right}"
end

puts (five ** 3).to_s
puts (five ** 0).to_s
puts (five ** -2).to_s
puts (BN.new(2) ** BN.new(100)).to_s
puts (BN.new(0) ** 0).to_s

puts (seven + BN.new("5")).class
puts (seven / 2).class
puts (seven / 2).size

begin
  seven / 0
rescue OpenSSL::BNError => e
  puts "/: #{e.class}: #{e.message}"
end
begin
  seven % BN.new(0)
rescue OpenSSL::BNError => e
  puts "%: #{e.class}: #{e.message}"
end

def refuse(label)
  yield
rescue TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

refuse("+") { seven + nil }
refuse("-") { seven - "3" }
refuse("*") { seven * 1.5 }
refuse("/") { seven / "2" }
refuse("%") { seven % nil }
refuse("**") { seven ** 1.5 }
