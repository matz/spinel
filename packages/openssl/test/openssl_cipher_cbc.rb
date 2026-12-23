# OpenSSL::Cipher AES-{128,192,256}-CBC: NIST SP 800-38A F.2.1/F.2.3/F.2.5
# test vectors, PKCS#7 padding, chunked streaming update/final, padding = 0,
# non-AEAD error checks, and bad-decrypt handling.
require "openssl"

%w[aes-128-cbc aes-192-cbc aes-256-cbc].each do |name|
  c = OpenSSL::Cipher.new(name)
  p [c.name, c.key_len, c.iv_len, c.block_size, c.authenticated?]
end

# NIST SP 800-38A F.2.1 / F.2.3 / F.2.5 vectors (no padding, 4 blocks)
pt = [
  "6bc1bee22e409f96e93d7e117393172a" +
  "ae2d8a571e03ac9c9eb76fac45af8e51" +
  "30c81c46a35ce411e5fbc1191a0a52ef" +
  "f69f2445df4f9b17ad2b417be66c3710"
].pack("H*")
iv = ["000102030405060708090a0b0c0d0e0f"].pack("H*")

vectors = [
  [
    "aes-128-cbc",
    "2b7e151628aed2a6abf7158809cf4f3c",
    "7649abac8119b246cee98e9b12e9197d" +
    "5086cb9b507219ee95db113a917678b2" +
    "73bed6b8e3c1743b7116e69e22229516" +
    "3ff1caa1681fac09120eca307586e1a7"
  ],
  [
    "aes-192-cbc",
    "8e73b0f7da0e6452c810f32b809079e562f8ead2522c6b7b",
    "4f021db243bc633d7178183a9fa071e8" +
    "b4d9ada9ad7dedf4e5e738763f69145a" +
    "571b242012fb7ae07fa9baac3df102e0" +
    "08b0e27988598881d920a9e64f5615cd"
  ],
  [
    "aes-256-cbc",
    "603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4",
    "f58c4c04d6e5f1ba779eabfb5f7bfbd6" +
    "9cfc4e967edb808d679f777bc6702c7d" +
    "39f23369a9d9bacfa530e26304231461" +
    "b2eb05e2c39be9fcda6c19078c6a9d1b"
  ],
]

vectors.each do |name, key_hex, ct_hex|
  key = [key_hex].pack("H*")
  expected_ct = [ct_hex].pack("H*")

  e = OpenSSL::Cipher.new(name).encrypt
  e.padding = 0
  e.key = key
  e.iv = iv
  got_ct = e.update(pt) + e.final
  p [name, :nist_enc, got_ct == expected_ct]

  d = OpenSSL::Cipher.new(name).decrypt
  d.padding = 0
  d.key = key
  d.iv = iv
  got_pt = d.update(expected_ct) + d.final
  p [name, :nist_dec, got_pt == pt]
end

# Chunked streaming encrypt/decrypt with default PKCS#7 padding
key256 = (0..31).map(&:chr).join
iv16 = (0..15).map(&:chr).join
["", "a", "0123456789abcdef", "0123456789abcdefX", "hello world " * 5].each do |msg|
  e = OpenSSL::Cipher.new("aes-256-cbc").encrypt
  e.key = key256
  e.iv = iv16
  chunks = []
  i = 0
  while i < msg.bytesize
    chunks << e.update(msg.byteslice(i, 7))
    i += 7
  end
  chunks << e.final
  ct = chunks.join

  d = OpenSSL::Cipher.new("aes-256-cbc").decrypt
  d.key = key256
  d.iv = iv16
  pchunks = []
  j = 0
  while j < ct.bytesize
    pchunks << d.update(ct.byteslice(j, 5))
    j += 5
  end
  pchunks << d.final
  got = pchunks.join
  p [msg.bytesize, ct.bytesize, chunks.map(&:bytesize), pchunks.map(&:bytesize), got == msg]
end

# Wrong key / bad padding raises CipherError
e = OpenSSL::Cipher.new("aes-256-cbc").encrypt
e.key = key256
e.iv = iv16
ct = e.update("secret") + e.final
d = OpenSSL::Cipher.new("aes-256-cbc").decrypt
d.key = "\0" * 32
d.iv = iv16
begin
  d.update(ct) + d.final
  p :unexpected
rescue OpenSSL::Cipher::CipherError => ex
  p [:bad_decrypt, ex.class]
end

# Non-AEAD methods raise CipherError
c = OpenSSL::Cipher.new("aes-256-cbc")
begin
  c.auth_data = "x"
rescue OpenSSL::Cipher::CipherError => ex
  p [:auth_data, ex.message]
end
begin
  c.auth_tag = "x" * 16
rescue OpenSSL::Cipher::CipherError => ex
  p [:auth_tag_set, ex.message]
end
begin
  c.auth_tag
rescue OpenSSL::Cipher::CipherError => ex
  p [:auth_tag, ex.message]
end
begin
  c.iv_len = 12
rescue OpenSSL::Cipher::CipherError => ex
  p [:iv_len, ex.message]
end

# Failed CBC finalization with padding = 0 preserves buffered bytes for retry
r = OpenSSL::Cipher.new("aes-256-cbc").encrypt
r.padding = 0
r.key = key256
r.iv = iv16
r.update("0123456789")
begin
  r.final
  p :unexpected
rescue OpenSSL::Cipher::CipherError => ex
  p [:partial_final, ex.class]
end
ct_retry = r.update("abcdef") + r.final
rd = OpenSSL::Cipher.new("aes-256-cbc").decrypt
rd.padding = 0
rd.key = key256
rd.iv = iv16
p [:retry_ok, rd.update(ct_retry) + rd.final]

# CBC reset discards buffered input and restores the initial IV
rc = OpenSSL::Cipher.new("aes-256-cbc").encrypt
rc.key = key256
rc.iv = iv16
rc.update("partial")
rc.reset
ct_cbc_reset = rc.update("hello") + rc.final
rc_fresh = OpenSSL::Cipher.new("aes-256-cbc").encrypt
rc_fresh.key = key256
rc_fresh.iv = iv16
p [:cbc_reset, ct_cbc_reset == rc_fresh.update("hello") + rc_fresh.final]

# GCM reset and iv= clear per-message AAD
k16 = "k" * 16
iv_a = "a" * 12
iv_b = "b" * 12
g = OpenSSL::Cipher.new("aes-128-gcm").encrypt
g.key = k16
g.iv = iv_a
g.auth_data = "aad1"
g.update("one")
g.final
g.reset
g.iv = iv_a
ct_reset = g.update("two") + g.final
tag_reset = g.auth_tag

fresh_a = OpenSSL::Cipher.new("aes-128-gcm").encrypt
fresh_a.key = k16
fresh_a.iv = iv_a
p [:gcm_reset_aad, ct_reset == fresh_a.update("two") + fresh_a.final, tag_reset == fresh_a.auth_tag]

g2 = OpenSSL::Cipher.new("aes-128-gcm").encrypt
g2.key = k16
g2.iv = iv_a
g2.auth_data = "aad2"
g2.update("one")
g2.final
g2.iv = iv_b
ct_iv = g2.update("three") + g2.final
tag_iv = g2.auth_tag

fresh_b = OpenSSL::Cipher.new("aes-128-gcm").encrypt
fresh_b.key = k16
fresh_b.iv = iv_b
p [:gcm_iv_aad, ct_iv == fresh_b.update("three") + fresh_b.final, tag_iv == fresh_b.auth_tag]
