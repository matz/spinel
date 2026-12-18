# spinel: int64
require "openssl"
BN = OpenSSL::BN
puts BN.new(4).mod_exp(13, 497).to_s
puts BN.new(4).mod_exp(BN.new(13), BN.new(497)).to_s
puts BN.new(4).mod_exp(13, -497).to_s
puts BN.new(-4).mod_exp(3, 497).to_s
puts BN.new(4).mod_exp(3, 1).to_s
puts BN.new(4).mod_exp(0, 497).to_s
puts BN.new(2).mod_exp(2**70, 2**89 - 1).to_s
puts BN.new("123456789012345678901234567890").mod_exp(65537, BN.new("1000000000000000000000000000057")).to_s
begin
  BN.new(4).mod_exp(13, 0)
rescue OpenSSL::BNError => e
  puts "mod_exp: #{e.class}"
end

puts BN.new(3).mod_inverse(11).to_s
puts BN.new(-3).mod_inverse(11).to_s
puts BN.new(3).mod_inverse(-11).to_s
puts BN.new(3).mod_inverse(BN.new(2**89 - 1)).to_s
[[2, 4], [4, 0], [4, 1]].each do |value, modulus|
  begin
    BN.new(value).mod_inverse(modulus)
  rescue OpenSSL::BNError => e
    puts "mod_inverse(#{value}, #{modulus}): #{e.class}: #{e.message}"
  end
end

puts BN.new(12).gcd(18).to_s
puts BN.new(-12).gcd(18).to_s
puts BN.new(0).gcd(0).to_s
puts BN.new(0).gcd(9).to_s
puts BN.new(2**80).gcd(2**70 * 3).to_s
puts BN.new(17).gcd(BN.new(5)).to_s

def refuse(label)
  yield
rescue TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

refuse("mod_exp") { BN.new(4).mod_exp("13", 497) }
refuse("mod_exp") { BN.new(4).mod_exp(13, nil) }
refuse("mod_inverse") { BN.new(4).mod_inverse("11") }
refuse("gcd") { BN.new(4).gcd(1.5) }

begin
  BN.new(4).mod_exp(3, 0)
rescue OpenSSL::BNError => e
  puts "mod_exp(4, 3, 0): #{e.class}: #{e.message.inspect}"
end
