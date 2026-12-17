# A collection on another worker can run while libcrypto derives the key.
require "openssl"

worker = Thread.new do
  OpenSSL::KDF.pbkdf2_hmac("p\0w", salt: "s\0t", iterations: 100000, length: 32, hash: "SHA256")
end
GC.start
puts worker.value.unpack1("H*")
