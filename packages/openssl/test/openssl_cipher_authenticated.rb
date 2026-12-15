require "openssl"

%w[aes-128-gcm aes-256-gcm AES-128-GCM AES-256-GCM aes-128-ctr aes-192-ctr aes-256-ctr AES-128-CTR AES-256-CTR].each do |name|
  c = OpenSSL::Cipher.new(name)
  a0 = c.authenticated?
  c.encrypt
  a1 = c.authenticated?
  c.decrypt
  a2 = c.authenticated?
  p [name, c.respond_to?(:authenticated?), a0, a1, a2]
end

# Stays true across a full GCM encrypt/decrypt cycle.
g = OpenSSL::Cipher.new("aes-256-gcm")
g.encrypt
key = "0" * 32
iv = "1" * 12
g.key = key
g.iv = iv
g.auth_data = ""
ct = g.update("hello") + g.final
tag = g.auth_tag
p [:gcm_after_enc, g.authenticated?]

d = OpenSSL::Cipher.new("aes-256-gcm")
d.decrypt
d.key = key
d.iv = iv
d.auth_tag = tag
d.auth_data = ""
pt = d.update(ct) + d.final
p [:gcm_after_dec, d.authenticated?, pt]

# Stays false across a CTR update/final cycle.
ctr = OpenSSL::Cipher.new("aes-128-ctr")
ctr.encrypt
ctr.key = "0" * 16
ctr.iv = "1" * 16
out = ctr.update("hello") + ctr.final
p [:ctr_after_enc, ctr.authenticated?, out.bytesize]

# Uninitialized allocated Cipher raises RuntimeError.
begin
  OpenSSL::Cipher.allocate.authenticated?
  p :unexpected
rescue RuntimeError => e
  p [:alloc, e.class, e.message]
end
