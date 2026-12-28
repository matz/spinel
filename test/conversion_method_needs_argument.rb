# A conversion method that cannot be called with no argument: the call raises
# ArgumentError, for an object of a known class and for one held beside other
# values.
class Req
  def to_hash(x) = { a: x }
  def to_f(x) = x
end
class Key
  def to_hash(x:) = { a: x }
end
class More
  def to_hash(x, y = 1, *z) = { a: x }
end
class Blk
  def to_hash(x, &b) = { a: x }
end
class NoHash
  def to_hash(x) = 3
end
class Opt
  def to_hash(x = 5, **o) = { a: x }
end
class Sub < Req; end
class Plain; end

def t(label)
  puts "#{label}: #{yield.inspect}"
rescue ArgumentError, TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

req = Req.new
key = Key.new
more = More.new
blk = Blk.new
no = NoHash.new
opt = Opt.new
sub = Sub.new
plain = Plain.new
t("req") { Hash(req) }
t("key") { Hash(key) }
t("more") { Hash(more) }
t("blk") { Hash(blk) }
t("no hash") { Hash(no) }
t("opt") { Hash(opt) }
t("sub") { Hash(sub) }
t("plain") { Hash(plain) }
t("float") { Float(req) }

[req, key, more, blk, no, opt, sub, plain, nil, { z: 1 }].each do |o|
  t("mixed Hash #{o.class}") { Hash(o) }
  t("mixed ** #{o.class}") { { b: 1, **o } }
end
[req, 1.5, plain].each { |o| t("mixed Float #{o.class}") { Float(o) } }
