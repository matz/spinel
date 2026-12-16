# PBKDF2's digests, key lengths and refusals, against CRuby's.
require "openssl"

def key(pass, salt, iterations, length, hash)
  OpenSSL::KDF.pbkdf2_hmac(pass, salt: salt, iterations: iterations, length: length, hash: hash)
end

# RFC 6070 (SHA-1), and SHA-2 digests, over one block and more.
p key("password", "salt", 4096, 20, "SHA1").unpack1("H*")
p key("pass\0word", "sa\0lt", 4096, 16, "sha1").unpack1("H*")
%w[SHA224 SHA256 SHA384 SHA512].each do |name|
  p [name, key("password", "salt", 3, 65, name).unpack1("H*")]
end
p key("password", "salt", 3, 32, OpenSSL::Digest.new("SHA512")).unpack1("H*")
p key("", "", 1, 8, "SHA256").unpack1("H*")
p key("k" * 200, "s" * 300, 2, 33, "SHA256").unpack1("H*")
binary = key("password", "salt", 5, 32, "SHA256")
p binary.encoding, binary.bytesize, binary.unpack1("H*")
p key("password", "salt", 1, 0, "SHA256")

def refused
  yield
  puts "accepted"
rescue => e
  puts e.class
end

refused { key("password", "salt", 0, 8, "SHA256") }
refused { key("password", "salt", -1, 8, "SHA256") }
refused { key("password", "salt", 1, -1, "SHA256") }
refused { key("password", "salt", 1, 8, "nope") }
refused { key(nil, "salt", 1, 8, "SHA256") }
refused { key("password", nil, 1, 8, "SHA256") }
refused { key("password", "salt", 1, 0, "nope") }
refused { key("password", "salt", 1, 8, "SHA256\0tail") }
refused { key("password", "salt", 1, 8, nil) }
