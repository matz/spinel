# spinel: int64
# OpenSSL::KDF.scrypt: RFC 7914's vectors, the arguments' conversions and the refusals, against CRuby's.
require "openssl"

# RFC 7914, section 12.
p OpenSSL::KDF.scrypt("", salt: "", N: 16, r: 1, p: 1, length: 64).unpack1("H*")
p OpenSSL::KDF.scrypt("password", salt: "NaCl", N: 1024, r: 8, p: 16, length: 64).unpack1("H*")
p OpenSSL::KDF.scrypt("pleaseletmein", salt: "SodiumChloride", N: 16384, r: 8, p: 1, length: 64).unpack1("H*")

def t(pass = "p", **changes)
  options = { salt: "s", N: 16, r: 1, p: 1, length: 8 }.merge(changes)
  key = OpenSSL::KDF.scrypt(pass, **options)
  p [key.encoding, key.bytesize, key.unpack1("H*")]
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

class Cost
  def to_int = 16
end

class BadCost
  def to_int = "x"
end

class Bytes
  def to_str = "s"
end

t
t("a\0b", salt: "c\0d")
t(Bytes.new, salt: Bytes.new)
t(length: 0)
t(N: 16.9, r: 1.5, p: 1.5, length: 8.9)
t(N: Cost.new)

# The cost is a power of two above 1, the others positive.
t(N: 0)
t(N: 1)
t(N: 15)
t(N: -1)
t(r: 0)
t(p: 0)
t(length: -1)

# Numbers outside the C types.
t(N: 2**64)
t(N: -2**64)
t(N: -2**63 - 1)
t(N: 1e30)
t(N: Float::NAN)
t(r: 2**64)
t(p: 2**64)
t(length: 2**64)
t(length: 1e30)

# No conversion; the first bad argument raises.
t(nil)
t(1)
t(salt: nil)
t(N: nil)
t(N: "16")
t(N: true)
t(N: BadCost.new)
t(length: nil)
t(length: "8")
t(nil, salt: 1, N: nil)
t(N: "a", length: nil)
t(N: 3, length: -1)

# The keywords.
def keywords
  yield
rescue ArgumentError => e
  puts e.message
end
keywords { OpenSSL::KDF.scrypt("p") }
keywords { OpenSSL::KDF.scrypt("p", salt: "s", N: 2, r: 1, p: 1) }
keywords { OpenSSL::KDF.scrypt("p", salt: "s", N: 2, r: 1, p: 1, length: 1, z: 1) }
keywords { OpenSSL::KDF.scrypt("p", salt: "s", N: 2, r: 1, p: 1, length: 1, z: 1, y: 2) }
