require "openssl"
def try(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue Exception => e
  puts "#{label}: #{e.class}: #{e.message}"
end
ec = OpenSSL::PKey::EC.generate("prime256v1")
pt = ec.public_key
p pt.to_bn.to_s(2).bytesize
p pt.to_bn(:compressed).to_s(2).bytesize
p pt.to_bn(:hybrid).to_s(2).bytesize
p pt.to_bn(:uncompressed).class
p pt.to_bn.to_s(2) == pt.to_octet_string(:uncompressed)
p pt.to_bn(:compressed).to_s(2) == pt.to_octet_string(:compressed)
p pt.to_bn(:hybrid).to_s(2) == pt.to_octet_string(:hybrid)
p pt.to_bn.to_s(2).unpack1("H*")[0, 2]
raw = pt.to_bn.to_s(2)
p raw.byteslice(1, 32).bytesize, raw.byteslice(33, 32).bytesize
group = OpenSSL::PKey::EC::Group.new("prime256v1")
gen = group.generator
p gen.to_bn.to_s(16)[0, 10]
p gen.to_bn(:compressed).to_s(16)
p gen.to_bn(:hybrid).to_s(16)[0, 6]
inf = OpenSSL::PKey::EC::Point.new(group)
p inf.to_bn.to_i, inf.to_bn(:compressed).to_i
p OpenSSL::PKey::EC::Point.new(group, pt.to_bn).to_octet_string(:uncompressed) == pt.to_octet_string(:uncompressed)
try("bad symbol") { pt.to_bn(:x) }
try("nil") { pt.to_bn(nil) }
try("string") { pt.to_bn("compressed") }
try("two args") { pt.to_bn(:compressed, 1) }
