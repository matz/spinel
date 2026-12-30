# Numeric addresses and their reverse DNS names.
require "resolv"

%w[192.0.2.1 0.0.0.0 255.255.255.255].each { |s| puts Resolv::IPv4.create(s).to_s, Resolv::IPv4.create(s).to_name.to_s }
%w[::1 :: 2001:db8::1 2001:DB8:0:0:1:0:0:1 fe80::1:2 1:2:3:4:5:6:7:8 1:0:3:0:5:0:7:0 ::ffff:1.2.3.4 1::].each do |s|
  address = Resolv::IPv6.create(s)
  puts address.to_s
end
puts Resolv::IPv6.create("2001:db8::1").to_name.to_s
puts Resolv::IPv4.create("1.2.3.4") == Resolv::IPv4.create("1.2.3.4")
puts Resolv::IPv6.create("::1") == Resolv::IPv6.create("0::1")
["1.2.3", "1.2.3.400"].each do |s|
  Resolv::IPv4.create(s)
rescue ArgumentError => e
  puts e.message
end

p Resolv::IPv4.create("192.0.2.1").address.bytes
p Resolv::IPv6.create("1:0:0:2:0:0:0:3").to_s
p Resolv::IPv6.create("::1").address.bytes
["::ffff:999.0.0.1", "fe80::1%lo0", "1::2::3", 1].each do |arg|
  Resolv::IPv6.create(arg)
rescue ArgumentError => e
  puts e.message
end
