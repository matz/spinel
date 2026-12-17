require "openssl"

octets = OpenSSL::ASN1::OctetString("\x00\xff".b)
p [octets.tag, octets.tag_class, octets.value.bytesize]
puts octets.to_der.unpack1("H*")
puts OpenSSL::ASN1::OctetString.new("".b).to_der.unpack1("H*")
oid = OpenSSL::ASN1::ObjectId("prime256v1")
puts OpenSSL::ASN1::ASN1Data.new([oid], 0, :CONTEXT_SPECIFIC).to_der.unpack1("H*")
puts OpenSSL::ASN1::ASN1Data.new([octets, octets], 1, :CONTEXT_SPECIFIC).to_der.unpack1("H*")
long = OpenSSL::ASN1::OctetString("x" * 128)
puts OpenSSL::ASN1::ASN1Data.new([long], 30, :CONTEXT_SPECIFIC).to_der.byteslice(0, 6).unpack1("H*")
