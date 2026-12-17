require "openssl"

key = OpenSSL::PKey::EC.generate("prime256v1")
[ key.private_to_der, key.private_to_pem, key.public_to_der ].each do |encoded|
  copy = OpenSSL::PKey::EC.new(encoded)
  p [copy.private?, copy.public?, copy.public_to_der == key.public_to_der]
end
begin
  OpenSSL::PKey::EC.new("invalid")
rescue OpenSSL::PKey::ECError => e
  puts e.class
end
