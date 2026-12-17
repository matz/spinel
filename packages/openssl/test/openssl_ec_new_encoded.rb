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

# Both are valid SubjectPublicKeyInfo encodings, but neither is EC.
rsa = %(MIGfMA0GCSqGSIb3DQEBAQUAA4GNADCBiQKBgQCxdCT/xAqgJKzL7z3NY2Ck0dpZn7qjry2wituMwrqmhuLqLDjc2/0m/OP6M3w6LXAAr5QXLaMXsTJp9/J8cdyhyeNN/pTh9KjPXjlWz9+iVT2wqcRPy6Pel16SYCEZtqaUzyOn3hTC3z/ON67Os6dpoaWllJHUgAUqELevrlEGhwIDAQAB).unpack1("m0")
ed25519 = ["302a300506032b6570032100d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"].pack("H*")
[rsa, ed25519].each do |der|
  p OpenSSL::PKey.read(der).class
  begin
    OpenSSL::PKey::EC.new(der)
  rescue OpenSSL::PKey::ECError => e
    p [e.class, e.message]
  end
end
