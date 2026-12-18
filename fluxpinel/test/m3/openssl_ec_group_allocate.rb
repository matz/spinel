# A Group that was allocated and not initialized has no curve: order raises
# the Group's error.
require "openssl"

begin
  OpenSSL::PKey::EC::Group.allocate.order
  puts "accepted"
rescue OpenSSL::PKey::EC::Group::Error => e
  puts e.class
end
p OpenSSL::PKey::EC::Group.new("prime256v1").order.to_s(16)
