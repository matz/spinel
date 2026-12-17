require "openssl"

group = OpenSSL::PKey::EC::Group.new("prime256v1")
g = group.generator
puts g.to_octet_string(:compressed).unpack1("H*")
puts g.mul(2).to_octet_string(:compressed).unpack1("H*")
puts g.mul(OpenSSL::BN.new(2)).mul(3).to_octet_string(:compressed) == g.mul(6).to_octet_string(:compressed)
puts g.mul(0).to_octet_string(:uncompressed).unpack1("H*")
puts g.mul(group.order).to_octet_string(:compressed).unpack1("H*")
puts g.mul(-1).to_octet_string(:compressed).unpack1("H*")
puts g.to_octet_string(:compressed).unpack1("H*")
