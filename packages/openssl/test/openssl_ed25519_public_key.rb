require "openssl"

# An Ed25519 public key read from a SubjectPublicKeyInfo -- what an EdDSA JWT
# verifier builds from a JWK's x -- verifies, and only verifies.
PUBLIC_DER = %(MCowBQYDK2VwAyEAHMjQCn6HcF+yIaTiMxwgbWq7qusHNx03PIM9L71APHI=).unpack1("m0")
PUBLIC_PEM = %(LS0tLS1CRUdJTiBQVUJMSUMgS0VZLS0tLS0KTUNvd0JRWURLMlZ3QXlFQUhNalFDbjZIY0YreUlhVGlNeHdnYldxN3F1c0hOeDAzUElNOUw3MUFQSEk9Ci0tLS0tRU5EIFBVQkxJQyBLRVktLS0tLQo=).unpack1("m0")
PRIVATE_PEM = %(LS0tLS1CRUdJTiBQUklWQVRFIEtFWS0tLS0tCk1DNENBUUF3QlFZREsyVndCQ0lFSURveXdGY3FtQWVBS3JnUzlkMUxYeGJyZGFXVVZZczlTN3E1L1pnSzhpOEoKLS0tLS1FTkQgUFJJVkFURSBLRVktLS0tLQo=).unpack1("m0")
RAW_PUBLIC = %(HMjQCn6HcF+yIaTiMxwgbWq7qusHNx03PIM9L71APHI=).unpack1("m0")
SIGNATURE = %(xcA64gCNfKrK6Yu4qqes+J/CDDnbweJGXHNfV+UaM9/D8SuQ2z54R9k5E2MC7I2PJR+0Q9RO+SDgUSXVbBbvCg==).unpack1("m0")
OTHER_SIGNATURE = %(+lXvzlJIxoHBug2Hg4jnTP3mitVu9FnItOqw05+5qVCrmWvC5qt/g2oSbjXpwnYhk1AVwJqlyLvH77vEoBHBCA==).unpack1("m0")

[PUBLIC_DER, PUBLIC_PEM].each do |source|
  key = OpenSSL::PKey.read(source)
  p [key.class, key.oid, key.raw_public_key == RAW_PUBLIC]
  p [key.verify(nil, SIGNATURE, "signing input"), key.verify(nil, SIGNATURE, "signing inpuT"),
     key.verify(nil, OTHER_SIGNATURE, "signing input"), key.verify(nil, SIGNATURE.byteslice(0, 10), "signing input")]
end

private_key = OpenSSL::PKey.read(PRIVATE_PEM)
p [private_key.oid, private_key.raw_public_key == RAW_PUBLIC, private_key.verify(nil, SIGNATURE, "signing input")]
p OpenSSL::PKey.read(PUBLIC_DER).verify(nil, private_key.sign(nil, "fresh"), "fresh")

public_key = OpenSSL::PKey.read(PUBLIC_DER)
begin
  public_key.sign(nil, "x")
rescue OpenSSL::PKey::PKeyError => e
  p [e.class, e.message]
end
[PUBLIC_DER, PRIVATE_PEM].each do |source|
  begin
    OpenSSL::PKey::RSA.new(source)
  rescue OpenSSL::PKey::PKeyError => e
    p [e.class, e.message]
  end
end
begin
  public_key.verify("SHA256", SIGNATURE, "signing input")
rescue OpenSSL::PKey::PKeyError => e
  p e.class
end
