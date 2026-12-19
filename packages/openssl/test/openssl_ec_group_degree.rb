# EC::Group#degree is EC_GROUP_get_degree, the bit size of the field; an allocated group raises Group::Error.
require "openssl"

%w[prime256v1 secp384r1 secp521r1 secp256k1].each do |name|
  p OpenSSL::PKey::EC::Group.new(name).degree
end

begin
  OpenSSL::PKey::EC::Group.allocate.degree
rescue OpenSSL::PKey::EC::Group::Error => e
  puts "#{e.class}: #{e.message}"
end

group = OpenSSL::PKey::EC::Group.allocate
begin
  group.send(:initialize, "bogus-curve")
rescue OpenSSL::PKey::EC::Group::Error => e
  puts e.class
end

begin
  p group.degree
rescue OpenSSL::PKey::EC::Group::Error => e
  puts "#{e.class}: #{e.message}"
end

group.send(:initialize, "prime256v1")
p group.degree
