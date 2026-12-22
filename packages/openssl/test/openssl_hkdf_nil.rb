# A nil or non-String argument to KDF.hkdf raises TypeError, as CRuby does,
# instead of NoMethodError from the String methods the body calls on it.
require "openssl"

def try(label)
  r = begin
    yield.unpack1("H*")[0, 16]
  rescue => e
    "#{e.class}: #{e.message}"
  end
  puts "#{label}: #{r}"
end

def hk(ikm: "i", salt: "s", info: "n", length: 8)
  OpenSSL::KDF.hkdf(ikm, salt: salt, info: info, length: length, hash: "SHA256")
end

class Str
  def initialize(s) = @s = s
  def to_str = @s
end

try("strings") { hk }
try("empty salt") { hk(salt: "") }
try("to_str salt") { hk(salt: Str.new("s")) }
try("to_str empty salt") { hk(salt: Str.new("")) }
try("to_str info") { hk(info: Str.new("n")) }
try("to_str ikm") { hk(ikm: Str.new("i")) }
try("nil salt") { hk(salt: nil) }
try("nil info") { hk(info: nil) }
try("nil ikm") { hk(ikm: nil) }
try("Integer salt") { hk(salt: 1) }
try("Integer info") { hk(info: 1) }
try("nil salt, bad length") { hk(salt: nil, length: -1) }
try("nil info, bad length") { hk(info: nil, length: -1) }
try("nil ikm, bad length") { hk(ikm: nil, length: -1) }
