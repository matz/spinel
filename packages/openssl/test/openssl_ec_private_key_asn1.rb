require "openssl"

# Assemble an ECPrivateKey with a fixed test scalar and its public point.
group = OpenSSL::PKey::EC::Group.new("prime256v1")
point = group.generator.mul(2).to_octet_string(:uncompressed)
curve = OpenSSL::ASN1::ObjectId("prime256v1")
bits = OpenSSL::ASN1::BitString(point)
der = OpenSSL::ASN1::Sequence([
  OpenSSL::ASN1::Integer(OpenSSL::BN.new(1)),
  OpenSSL::ASN1::OctetString("\x00".b * 31 + "\x02".b),
  OpenSSL::ASN1::ASN1Data.new([curve], 0, :CONTEXT_SPECIFIC),
  OpenSSL::ASN1::ASN1Data.new([bits], 1, :CONTEXT_SPECIFIC)
]).to_der

key = OpenSSL::PKey::EC.new(der)
p key.private?
p key.public_key.to_octet_string(:uncompressed) == point
digest = OpenSSL::Digest::SHA256.digest("hello")
p key.dsa_verify_asn1(digest, key.dsa_sign_asn1(digest))
