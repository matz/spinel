require "openssl"

[
  "0", "1", "2", "3", "4", "7", "8", "255", "256",
  "-1", "-2", "-255", "-256",
  "9223372036854775807", "-9223372036854775808",
  "18446744073709551616", "-18446744073709551616",
  "1267650600228229401496703205376", "-1267650600228229401496703205376"
].each do |dec|
  bn = OpenSSL::BN.new(dec)
  puts "#{dec}: #{bn.num_bits} #{bn.num_bytes}"
end

alloc = OpenSSL::BN.allocate
puts "alloc: #{alloc.num_bits} #{alloc.num_bytes}"

rsa = OpenSSL::PKey::RSA.generate(3072)
puts "rsa_n: #{rsa.n.num_bits} #{rsa.n.num_bytes}"
