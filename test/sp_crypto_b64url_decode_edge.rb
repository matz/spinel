# spinel: not-cruby -- uses ffi_func to call lib/sp_crypto.c sp_crypto_b64url_decode directly.
# Edge tests for sp_crypto_b64url_decode 256-byte LUT: full RFC 4648 §5 alphabet,
# padded and unpadded tails, embedded NULs, invalid chars (including high-bit bytes
# 0x80..0xff and standard-base64 + /), and invalid chars in every quad/tail position.
module CryptoB64U
  ffi_func :sp_crypto_b64url_encode, [:str], :str
  ffi_func :sp_crypto_b64url_decode, [:str], :binstr
end

# Full 64-symbol Base64URL alphabet round-trip (48 bytes -> 64 chars covering all indices 0..63)
alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
dec_alpha = CryptoB64U.sp_crypto_b64url_decode(alphabet)
p [:alpha_len, dec_alpha.bytesize]
p [:alpha_roundtrip, CryptoB64U.sp_crypto_b64url_encode(dec_alpha) == alphabet]

# Empty, rem==2 (1 byte), rem==3 (2 bytes), rem==0 (3 bytes), padded and unpadded
p [:empty, CryptoB64U.sp_crypto_b64url_decode("")]
p [:unpad_1, CryptoB64U.sp_crypto_b64url_decode("YQ")]
p [:pad_1, CryptoB64U.sp_crypto_b64url_decode("YQ==")]
p [:unpad_2, CryptoB64U.sp_crypto_b64url_decode("YWI")]
p [:pad_2, CryptoB64U.sp_crypto_b64url_decode("YWI=")]
p [:full_3, CryptoB64U.sp_crypto_b64url_decode("YWJj")]
p [:hello_unpad, CryptoB64U.sp_crypto_b64url_decode("aGVsbG8")]
p [:hello_pad, CryptoB64U.sp_crypto_b64url_decode("aGVsbG8=")]
p [:url_syms, CryptoB64U.sp_crypto_b64url_decode("-__-").unpack1("H*")]
p [:nul_bytes, CryptoB64U.sp_crypto_b64url_decode("AAAA").unpack1("H*")]

# Invalid characters in every quad position (0, 1, 2, 3), standard b64 '+/', space, high-bit bytes
[
  "!AAA", "A!AA", "AA!A", "AAA!",
  "+AAA", "/AAA", " AA=", "AA\nA",
  "\x80AAA", "A\xffAA", "AA\xfeA", "AAA\x81",
  "!A", "A!", "\x80A", "A\xff",
  "!AA", "A!A", "AA!", "AA\x80",
  "YWJj!AAA", "YWJj!A", "YWJjAA!",
].each_with_index do |bad, i|
  res = CryptoB64U.sp_crypto_b64url_decode(bad)
  p [:bad, i, res.bytesize]
end
