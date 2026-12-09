# spinel: not-cruby -- uses ffi_func to call lib/sp_crypto.c directly; expected verified against OpenSSL::KDF.pbkdf2_hmac.
# PBKDF2-HMAC-SHA256 vectors and edge cases for sp_crypto_pbkdf2_sha256_b64url*
# against OpenSSL::KDF.pbkdf2_hmac (RFC 8018 / RFC 6070 input shapes):
#   - multi-iteration midstate reuse (iters = 1, 2, 4096)
#   - password lengths around the 64-byte HMAC block size (0, 64, 65)
#   - salt lengths around SHA-256 padding/block edges (0, 52, 60, 252, >252)
#   - embedded NUL bytes in password and salt
#   - 1-block and 2-block dklen (1, 16, 31, 32, 33, 40, 64) and clamps
module Crypto
  ffi_func :sp_crypto_pbkdf2_sha256_b64url,     [:str, :str, :int],       :str
  ffi_func :sp_crypto_pbkdf2_sha256_b64url_len, [:str, :str, :int, :int], :str
end

# RFC 6070 input shapes with SHA-256
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "salt", 1)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "salt", 2)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "salt", 4096)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 40)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("pass\0word", "sa\0lt", 4096, 16)

# Password length boundaries: empty, exact 64-byte block, >64 bytes (pre-hashed)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("", "salt", 3)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("k" * 64, "salt", 3)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("k" * 65, "salt", 3, 64)

# Salt length boundaries (slen + 4 at 4, 56, 64, 256) and >252 guard
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "", 3)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "s" * 52, 3)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "s" * 60, 3)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "s" * 252, 2, 64)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "s" * 253, 1, 32).bytesize

# dklen 1-block and 2-block boundaries and clamps
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 1)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 31)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 33)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 64)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 0, 32) ==
     Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "salt", 1)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 0) ==
     Crypto.sp_crypto_pbkdf2_sha256_b64url("password", "salt", 3)
puts Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 999) ==
     Crypto.sp_crypto_pbkdf2_sha256_b64url_len("password", "salt", 3, 64)
