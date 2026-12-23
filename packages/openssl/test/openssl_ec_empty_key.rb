# EC.new with a curve name or a Group makes a key with that group and
# neither half; pkeys are immutable, so the writers raise.
require "openssl"

def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

k = OpenSSL::PKey::EC.new("prime256v1")
show("class") { k.class }
show("group") { k.group.curve_name }
show("private?") { k.private? }
show("public?") { k.public? }
show("private_key?") { k.private_key? }
show("public_key?") { k.public_key? }
show("private_key") { k.private_key }
show("public_key") { k.public_key }
show("oid") { k.oid }
show("to_der") { k.to_der }
show("to_pem") { k.to_pem }
show("export") { k.export }
show("private_to_der") { k.private_to_der }
show("private_to_pem") { k.private_to_pem }
show("sign") { k.sign("SHA256", "x") }
begin
  k.dsa_verify_asn1("x" * 32, "\x30\x06\x02\x01\x00\x02\x01\x00")
  puts "dsa_verify_asn1: unexpected"
rescue OpenSSL::PKey::PKeyError
  puts "dsa_verify_asn1: PKeyError"
end
begin
  k.dsa_sign_asn1("x" * 32)
  puts "dsa_sign_asn1: unexpected"
rescue OpenSSL::PKey::PKeyError => e
  puts "dsa_sign_asn1: PKeyError (not public-only: #{!e.message.include?("public only")})"
end
show("generate_key!") { k.generate_key! }
show("private_key=") { k.private_key = OpenSSL::BN.new(5) }
show("public_key=") { k.public_key = nil }
show("group=") { k.group = OpenSSL::PKey::EC::Group.new("prime256v1") }
show("still empty") { [k.private?, k.public?] }

g = OpenSSL::PKey::EC.new(OpenSSL::PKey::EC::Group.new("secp384r1"))
show("from group") { [g.group.curve_name, g.private?, g.public?] }
w = OpenSSL::PKey::EC.new("sect571r1")
show("wide curve") { [w.group.curve_name, w.private?, w.public?] }
wg = OpenSSL::PKey::EC.new(OpenSSL::PKey::EC::Group.new("sect571r1"))
show("wide group") { wg.group.curve_name }
show("bad name") { OpenSSL::PKey::EC.new("nosuch") }
show("empty name") { OpenSSL::PKey::EC.new("") }
show("nil") { OpenSSL::PKey::EC.new(nil) }
show("no arguments") { OpenSSL::PKey::EC.new }
show("integer") { OpenSSL::PKey::EC.new(1) }
show("allocate") { OpenSSL::PKey::EC.allocate.private? }

src = OpenSSL::PKey::EC.generate("prime256v1")
show("pem") { OpenSSL::PKey::EC.new(src.private_to_pem).private? }
show("public der") { OpenSSL::PKey::EC.new(src.public_to_der).private? }
show("dsa_verify_asn1 mismatch") { src.dsa_verify_asn1("x" * 32, "\x30\x06\x02\x01\x00\x02\x01\x00") }
show("reinit") { src.send(:initialize, "secp384r1"); nil }
show("after reinit") { [src.group.curve_name, src.private?] }
