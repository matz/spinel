require "openssl"

# The form a JWK's key id is hashed over: SEQUENCE { UTF8String, UTF8String }.
text = OpenSSL::ASN1::UTF8String.new("a\u00e9")
p [text.class, text.tag, text.tag_class, text.value]
puts text.to_der.unpack1("H*")
puts OpenSSL::ASN1::UTF8String("").to_der.unpack1("H*")
puts OpenSSL::ASN1::UTF8String("x" * 200).to_der.byteslice(0, 4).unpack1("H*")
pair = OpenSSL::ASN1::Sequence([OpenSSL::ASN1::UTF8String.new("secret"), OpenSSL::ASN1::UTF8String.new("oct")])
puts OpenSSL::Digest::SHA256.hexdigest(pair.to_der)
[nil, 3].each do |value|
  begin
    OpenSSL::ASN1::UTF8String.new(value).to_der
  rescue TypeError => e
    puts e.message
  end
end
