# A collection on another worker can run while libcrypto derives the key.
require "openssl"

worker = Thread.new do
  OpenSSL::KDF.scrypt("p\0w", salt: "s\0t", N: 16384, r: 8, p: 2, length: 32)
end
GC.start
puts worker.value.unpack1("H*")
