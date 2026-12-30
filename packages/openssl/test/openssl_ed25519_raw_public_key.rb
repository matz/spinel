# An imported Ed25519 public key copies the bytes and can verify signatures.
require "openssl"

seed = ("\x01" * 32).b
key = OpenSSL::PKey.new_raw_private_key("ED25519", seed)
pub = key.raw_public_key
sig = key.sign(nil, "hello")
only = OpenSSL::PKey.new_raw_public_key("ED25519", pub)
pub.clear
puts only.oid
puts only.raw_public_key == key.raw_public_key
puts OpenSSL::PKey.new_raw_public_key("ed25519", "a" * 32).raw_public_key.encoding
puts only.verify(nil, sig, "hello")
puts only.verify(nil, sig, "hellp")
begin
  only.sign(nil, "hello")
rescue OpenSSL::PKey::PKeyError => e
  puts e.class
end
begin
  OpenSSL::PKey.new_raw_public_key("ED25519", "short")
rescue OpenSSL::PKey::PKeyError => e
  puts e.class
end
