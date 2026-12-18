# spinel: int64
require "openssl"
BN = OpenSSL::BN
minus = BN.new(-17)
five = BN.new(5)

[0, 1, 255, 256, -17, 2**63, 2**64, -(2**64), 2**200].each do |value|
  number = BN.new(value)
  puts "#{value}: bits=#{number.num_bits} bytes=#{number.num_bytes} zero=#{number.zero?} one=#{number.one?} odd=#{number.odd?} negative=#{number.negative?}"
end
puts BN.new(-1).one?

puts five.to_i
puts minus.to_i
puts BN.new(2**100).to_i

puts five.cmp(BN.new(9))
puts five.cmp(5)
puts five.cmp(2)
puts minus.cmp(BN.new(17))
puts (five <=> 7)
puts five == 5
puts five == BN.new(5)
begin
  five.cmp("5")
rescue TypeError => e
  puts "cmp: #{e.class}: #{e.message}"
end

puts (3 + five).to_s
puts (3 + five).class
puts (3 - five).to_s
puts (4 * five).to_s
puts five.coerce(3).inspect
puts five.coerce(2**70).inspect
puts (2**70 + five).to_s
puts five.coerce("12").inspect
[1.5, nil, :a, [1]].each do |other|
  five.coerce(other)
rescue TypeError => e
  puts "coerce #{other.inspect}: #{e.class}: #{e.message}"
end
begin
  1.5 + five
rescue TypeError => e
  puts "1.5 + bn: #{e.class}: #{e.message}"
end
