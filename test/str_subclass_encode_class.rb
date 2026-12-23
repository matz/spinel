# encode of a String subclass instance answers a new instance of its class,
# with a new object's instance variables
class Buffer < String
  attr_accessor :safe
  def initialize(x = "")
    super(x)
    puts "initialize"
  end
end
class Html < Buffer; end
class Wrapped < String
  def encode(*args) = super(*args)
end
class Kept < String
  def encode(a = nil) = super()
end

s = Buffer.new("a\u00e9")
s.safe = true
[s.encode, s.encode("UTF-8"), s.encode("US-ASCII", undef: :replace), s.encode(Encoding::UTF_8),
 s.encode("US-ASCII", "UTF-8", invalid: :replace, undef: :replace)].each do |o|
  p [o.class, o.safe, o.equal?(s), o.frozen?, o, o.bytesize]
end
e = s.encode!
p [e.class, e.equal?(s), e.safe]
f = s.force_encoding("BINARY")
p [f.class, f.equal?(s), f.safe]
s.force_encoding("UTF-8")
s.freeze
o = s.encode
p [o.class, o.frozen?, o.safe]
p [s.scrub.class, s.unicode_normalize.class, s.b.class]
o << "z"
p o, s
h = Html.new("h")
h.safe = true
o = h.encode
p [o.class, o.safe, o]

w = Wrapped.new("w")
p w.encode.class, w.encode("UTF-8").class, Kept.new("k").encode.class
p "plain".encode.class
# a binary receiver's encode is the target encoding's
b = Buffer.new("abc".b).encode("UTF-8")
p b.encoding, b.class
r = Buffer.new("a\xff".b).encode("UTF-8", invalid: :replace, undef: :replace)
p r, r.size, r.encoding
u = Buffer.new("\u00e9".b).encode("UTF-8", "UTF-8")
p u, u.size
f = Buffer.new("abc")
f.force_encoding("BINARY")
p f.encode("UTF-8").encoding
p File.basename(Buffer.new("a/b").encode), "x" + Buffer.new("y").encode
