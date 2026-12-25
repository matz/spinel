# X509::Store#verify with what it leaves on the store, X509::ExtensionFactory,
# and the extensions of a certificate that is being built or has been signed.
require "openssl"
include OpenSSL

def show(l)
  puts "#{l}: #{yield.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end

def mk(cn, key, iss, ikey, nb, na, serial, exts = [])
  c = X509::Certificate.new
  c.version = 2; c.serial = serial
  c.subject = X509::Name.parse("/CN=#{cn}"); c.issuer = X509::Name.parse("/CN=#{iss}")
  c.public_key = key; c.not_before = nb; c.not_after = na
  ef = X509::ExtensionFactory.new
  ef.subject_certificate = c
  exts.each { |a| c.add_extension(ef.create_extension(*a)) }
  c.sign(ikey, "SHA256"); c
end

now = Time.now
rk = PKey::EC.generate("prime256v1"); lk = PKey::EC.generate("prime256v1"); ik = PKey::EC.generate("prime256v1")
ca = [["basicConstraints", "CA:TRUE", true], ["keyUsage", "keyCertSign, cRLSign", true]]
root = mk("root", rk, "root", rk, now - 10, now + 1000, 1, ca)
int = mk("int", ik, "root", rk, now - 10, now + 1000, 2, ca)
leaf = mk("leaf", lk, "int", ik, now - 10, now + 1000, 3, [["keyUsage", "digitalSignature", true]])
old = mk("old", lk, "root", rk, now - 100, now - 50, 4)
s = X509::Store.new
show("fresh") { [s.error, s.error_string, s.chain] }
show("add") { s.add_cert(root).equal?(s) }
show("int") { [s.verify(int), s.error, s.error_string, s.chain.size] }
show("leaf no int") { [s.verify(leaf), s.error, s.error_string, s.chain.size] }
show("leaf int") { [s.verify(leaf, [int]), s.error, s.error_string, s.chain.map { |c| c.subject.to_s }] }
show("leaf nil") { s.verify(leaf, nil) }
show("old") { [s.verify(old), s.error, s.error_string] }
show("ok again") { [s.verify(root), s.error, s.error_string] }
show("bad cert") { s.verify("x") }
show("nil cert") { s.verify(nil) }
show("bad chain2") { s.verify(leaf, 1) }
ef = X509::ExtensionFactory.new
show("ef2") { e = X509::ExtensionFactory.new(root, leaf); [e.issuer_certificate.subject.to_s, e.subject_certificate.subject.to_s] }
show("ef bad") { ef.issuer_certificate = 1 }
show("bc") { ef.create_extension("basicConstraints", "CA:TRUE", true).to_a }
show("nocrit") { ef.create_extension("basicConstraints", "CA:TRUE").to_a }
show("crit in value") { ef.create_extension("basicConstraints", "critical,CA:FALSE").to_a }
show("one string") { ef.create_extension("basicConstraints = critical, CA:TRUE, pathlen:1").to_a }
show("array") { ef.create_extension(["keyUsage", "cRLSign", true]).to_a }
show("hash") { ef.create_extension({ "oid" => "keyUsage", "value" => "cRLSign", "critical" => true }).to_a }
show("ext") { ef.create_ext("subjectAltName", "DNS:a.example,IP:127.0.0.1").to_s }
show("unknown") { ef.create_extension("nope", "x") }
show("bad value") { ef.create_extension("basicConstraints", "zz") }
show("bad ku") { ef.create_extension("keyUsage", "zz") }
show("nil oid") { ef.create_extension(nil, "x") }
show("sym oid") { ef.create_extension(:keyUsage, "x") }
show("nil val") { ef.create_extension("keyUsage", nil) }
show("der val") { ef.create_extension("1.2.3.4", "ASN1:UTF8String:hi").to_a }
show("skid none") { ef.create_extension("subjectKeyIdentifier", "hash") }
ef.subject_certificate = leaf; ef.issuer_certificate = root
show("skid") { ef.create_extension("subjectKeyIdentifier", "hash").value.size }
show("akid none") { ef.create_extension("authorityKeyIdentifier", "keyid:always") }
# (the serial after it is printed as 1 or 01, by the version of OpenSSL)
show("akid issuer") { ef.create_extension("authorityKeyIdentifier", "issuer:always").value.lines.first.chomp }
show("exts signed") { leaf.extensions.map(&:to_a) }
u = X509::Certificate.new
show("add ret") { x = ef.create_extension("keyUsage", "cRLSign"); u.add_extension(x).equal?(x) }
show("add twice") { u.add_extension(ef.create_extension("keyUsage", "digitalSignature")); u.extensions.map(&:to_a) }
show("add bad") { u.add_extension(1) }
show("exts=") { u.extensions = [ef.create_extension("basicConstraints", "CA:TRUE")]; u.extensions.map(&:to_a) }
show("exts= bad") { u.extensions = [1] }
show("exts= bad2") { u.extensions = 1 }
show("exts kept") { u.extensions.size }
show("add signed") { leaf.add_extension(ef.create_extension("nsComment", "hi")); [leaf.extensions.size, leaf.verify(ik)] }
