# spinel: int64
# The error texts of PBKDF2 with a bad iteration count and of an EC::Group that was allocated but not initialized, as CRuby's libcrypto gives them.
require "openssl"

def t
  yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 0, length: 8, hash: "SHA256") }
begin
  OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: -1, length: 8, hash: "SHA256")
rescue OpenSSL::KDF::KDFError => e
  # The reason after the function name depends on libcrypto.
  puts e.message.split(":").first
end
t { OpenSSL::PKCS5.pbkdf2_hmac("p", "s", 0, 8, "SHA256") }
t { OpenSSL::PKCS5.pbkdf2_hmac_sha1("p", "s", 0, 8) }
t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 1, length: -1, hash: "SHA256") }
t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 2**40, length: 8, hash: "SHA256") }
t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 4294967297, length: 4, hash: "SHA256") }
t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 1, length: 4294967297, hash: "SHA256") }
t { p OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 1, length: 4, hash: "SHA256").unpack1("H*") }

class PBKDF2Count
  private

  def to_int = 1
end

class PBKDF2WideCount
  private

  def to_int = 4294967297
end

class PBKDF2Bytes
  def to_str = "p"
end

%w[SHA256 SHA512].each do |hash|
  t do
    key = OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 1.9, length: -0.5, hash: hash)
    p [key.bytesize, key.encoding.name]
  end
  t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: -0.5, length: 8, hash: hash) }
  t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 1, length: 2147483648.0, hash: hash) }
  t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: PBKDF2WideCount.new, length: 4, hash: hash) }
  t { OpenSSL::KDF.pbkdf2_hmac("p", salt: "s", iterations: 1, length: PBKDF2WideCount.new, hash: hash) }
  t do
    key = OpenSSL::KDF.pbkdf2_hmac(PBKDF2Bytes.new, salt: PBKDF2Bytes.new,
                                  iterations: PBKDF2Count.new, length: 4.9, hash: hash)
    p key == OpenSSL::KDF.pbkdf2_hmac("p", salt: "p", iterations: 1, length: 4, hash: hash)
  end
end

group = OpenSSL::PKey::EC::Group.allocate
t { group.order }
t { group.curve_name }
t { group.generator }
g = OpenSSL::PKey::EC::Group.new("prime256v1")
p g.curve_name
puts g.order.to_s(16)
