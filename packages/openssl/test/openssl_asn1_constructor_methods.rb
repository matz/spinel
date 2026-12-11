require "openssl"

# CRuby's ASN.1 constructor methods, the spelling a JWK-to-key converter
# uses: an RSA public key from its modulus and exponent, and an EC
# SubjectPublicKeyInfo from its point.
def hx(s) = [s].pack("H*")
def show(der) = puts(der.unpack1("H*"))

n = OpenSSL::BN.new(hx("00c2a5f1e0b4d3c2b1a0f9e8d7c6b5a4938271605f4e3d2c1b0a99887766554433"), 2)
e = OpenSSL::BN.new(hx("010001"), 2)
rsa = OpenSSL::ASN1::Sequence([OpenSSL::ASN1::Integer(n), OpenSSL::ASN1::Integer(e)])
p rsa.class
show rsa.to_der
p rsa.to_der == OpenSSL::ASN1::Sequence.new([OpenSSL::ASN1::Integer.new(n), OpenSSL::ASN1::Integer.new(e)]).to_der

algorithm = OpenSSL::ASN1::Sequence([OpenSSL::ASN1::ObjectId("1.2.840.10045.2.1"),
                                     OpenSSL::ASN1::ObjectId("1.2.840.10045.3.1.7")])
point = hx("04" + "11" * 32 + "22" * 32)
spki = OpenSSL::ASN1::Sequence([algorithm, OpenSSL::ASN1::BitString(point)])
show spki.to_der
p OpenSSL::ASN1::ObjectId("1.2.840.10045.2.1").class
p OpenSSL::ASN1::BitString(point).value == point
p OpenSSL::ASN1::Integer(5).to_der.unpack1("H*")
