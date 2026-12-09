require "openssl"

# CRuby's PKey#sign and #verify on an EC key: the digest named, the data
# unhashed, and the signature DER -- what an ES256 JWT verifier reaches for
# once it has converted JOSE's r || s.
PEM = <<~KEY
-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgyhkZxe8sgoswmi0N
i7zvUzsQ+qBJoLobtJ8SgLsRkdehRANCAAQkY/SEydFXgfqetzGmTSWWByx6CWQR
YZs1iSJ8H2uubbZEL+aqY4aGGVnLSuEH11cD87wiCyNk6WIbBzF6fC8T
-----END PRIVATE KEY-----
KEY
key = OpenSSL::PKey.read(PEM)
pub = OpenSSL::PKey.read(key.public_to_der)

sig = key.sign("SHA256", "signing input")
p sig.getbyte(0) == 0x30                       # a DER SEQUENCE, not r || s
p pub.verify("SHA256", sig, "signing input")
p pub.verify("SHA256", sig, "signing inpuT")   # other data
p pub.verify(OpenSSL::Digest.new("SHA256"), sig, "signing input")
p pub.verify("sha256", sig, "signing input")

# Interchangeable with the pre-hashed form.
p pub.dsa_verify_asn1(OpenSSL::Digest::SHA256.digest("signing input"), sig)
p pub.verify("SHA256", key.dsa_sign_asn1(OpenSSL::Digest::SHA256.digest("x")), "x")

# Other digests.
p pub.verify("SHA384", key.sign("SHA384", "d"), "d")
p pub.verify("SHA512", key.sign("SHA512", "d"), "d")
p pub.verify("SHA256", key.sign("SHA384", "d"), "d")  # signed with another digest

p pub.verify(nil, key.sign(nil, "d"), "d")            # no digest named: SHA256
p pub.verify("SHA256", key.sign(nil, "d"), "d")

# An empty signature does not verify; a raw r || s one is not DER.
p pub.verify("SHA256", "", "signing input")
begin
  p pub.verify("SHA256", key.sign_raw("SHA256", "signing input"), "signing input")
rescue OpenSSL::PKey::PKeyError => e
  p e.class
end

begin
  key.sign("NOPE", "x")
rescue OpenSSL::Digest::DigestError => e
  p e.class
end

begin
  pub.sign("SHA256", "x")
rescue ArgumentError => e
  p [e.class, e.message]
end
