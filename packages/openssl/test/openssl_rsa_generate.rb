# RSA.new(bits), RSA.generate and the parameter readers. A generated key is
# random, so the test prints sizes, the exponent, the relations between the
# parameters and the result of signing and verifying.
require "openssl"

key = OpenSSL::PKey::RSA.new(2048)
pub = key.public_key
p [pub.n.to_s(2).bytesize, pub.e.to_s(2).bytes]
p [key.class, key.private?, key.public?, pub.class, pub.private?]
p [key.n.class, key.e.class, key.d.class, key.p.class, key.q.class, key.dmp1.class, key.dmq1.class, key.iqmp.class]
p [key.n.to_s(2).bytesize * 8, key.e.to_i, key.n == pub.n, key.e == pub.e]
p [pub.d, pub.p, pub.q, pub.dmp1, pub.dmq1, pub.iqmp]
p [key.p.to_s(2).bytesize, key.q.to_s(2).bytesize, key.d.to_s(2).bytesize <= 256, key.n.to_s(2) == pub.n.to_s(2)]

sig = key.sign("SHA256", "message")
p [sig.bytesize, pub.verify("SHA256", sig, "message"), pub.verify("SHA256", sig, "massage")]
pss = key.sign_pss("SHA256", "message", salt_length: :digest, mgf1_hash: "SHA256")
p pub.verify_pss("SHA256", pss, "message", salt_length: :auto, mgf1_hash: "SHA256")

g = OpenSSL::PKey::RSA.generate(1024, 3)
p [g.n.to_s(2).bytesize * 8, g.e.to_i, g.private?, g.verify("SHA256", g.sign("SHA256", "x"), "x")]
h = OpenSSL::PKey::RSA.generate(1024)
p [h.e.to_i, h.n.to_s(2).bytesize, h.to_der.bytesize > 600]
again = OpenSSL::PKey::RSA.new(h.to_der)
p [again.n == h.n, again.d == h.d, again.verify("SHA256", h.sign("SHA256", "y"), "y")]
p OpenSSL::PKey::RSA.new(1024, 17).e.to_i

[[256], [-5], [1024, 4], [1024, 0]].each do |args|
  begin
    OpenSSL::PKey::RSA.generate(*args)
  rescue OpenSSL::PKey::PKeyError => e
    p [args, e.class, e.message]
  end
end

ec = OpenSSL::PKey::EC.generate("prime256v1")
p [:n, :e, :d, :p, :q, :dmp1, :dmq1, :iqmp].map { |m| ec.respond_to?(m) }

big = OpenSSL::PKey::RSA.generate(512, 1208925819614629174706183)
p [big.e.to_i, OpenSSL::PKey::RSA.new(512, 1208925819614629174706183).e.to_i]
[[512, false], [512, nil], [512, true], [512, :a], [512, -3], [512, 4]].each do |args|
  [:generate, :new].each do |m|
    OpenSSL::PKey::RSA.send(m, *args)
  rescue OpenSSL::PKey::PKeyError => e
    p [m, args, e.message]
  end
end
