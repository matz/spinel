# frozen_string_literal: true

require "openssl"

[
  0, 1, 2, 3, 4, 7, 8, 255, 256,
  -1, -2, -255, -256,
  (1 << 63) - 1, -(1 << 63),
  1 << 64, -(1 << 64),
  1 << 100, -(1 << 100),
  (1 << 3071) + 1
].each do |v|
  bn = OpenSSL::BN.new(v)
  p [bn.num_bits, bn.num_bytes]
end

alloc = OpenSSL::BN.allocate
p [alloc.num_bits, alloc.num_bytes]

rsa = OpenSSL::PKey::RSA.generate(3072)
p [rsa.n.num_bits, rsa.n.num_bytes]
