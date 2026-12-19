# OpenSSL::KDF.pbkdf2_hmac with each digest, and the arguments it refuses.
require "openssl"

def key(pass, salt, iter, len, hash)
  OpenSSL::KDF.pbkdf2_hmac(pass, salt: salt, iterations: iter, length: len, hash: hash)
end

["SHA1", "SHA224", "SHA256", "SHA384", "SHA512"].each do |name|
  p [name, key("password", "salt", 3, 24, name).unpack1("H*")]
end
p key("password", "salt", 2, 20, OpenSSL::Digest.new("SHA384")).unpack1("H*")
p key("password", "salt", 2, 20, OpenSSL::Digest::SHA256.new).unpack1("H*")
p OpenSSL::PKCS5.pbkdf2_hmac("password", "salt", 2, 20, "SHA512").unpack1("H*")
p key("password", "salt", 1, 0, "SHA256")

def refused
  yield
  puts "accepted"
rescue => e
  puts e.class
end

refused { key("password", "salt", 0, 8, "SHA256") }
refused { key("password", "salt", 1, -1, "SHA256") }
refused { key("password", "salt", 1, -1, "SHA384") }
refused { key("password", "salt", 1, 8, "nope") }
refused { key(nil, "salt", 1, 8, "SHA256") }
refused { key("password", nil, 1, 8, "SHA1") }
refused { key(nil, "salt", 1, 8, "SHA512") }
