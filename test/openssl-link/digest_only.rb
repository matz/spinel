# A program that requires openssl and opens no TLS connection: digests, HMAC,
# a KDF, a cipher and the SSL_OP_ constants. It links libcrypto and not
# libssl, nor the package's libssl half.
require "openssl"
p OpenSSL::Digest::SHA256.hexdigest("abc")
p OpenSSL::HMAC.hexdigest("SHA256", "key", "data")
p OpenSSL::KDF.pbkdf2_hmac("pass", salt: "salt", iterations: 2, length: 8, hash: "SHA256").unpack1("H*")
c = OpenSSL::Cipher.new("aes-128-ctr")
c.encrypt
c.key = ["2b7e151628aed2a6abf7158809cf4f3c"].pack("H*")
c.iv = ["f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff"].pack("H*")
p (c.update(["6bc1bee22e409f96e93d7e117393172a"].pack("H*")) + c.final).unpack1("H*")
p OpenSSL::SSL::OP_NO_TICKET.positive?
