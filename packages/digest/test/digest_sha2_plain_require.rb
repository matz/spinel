# `require "digest"` alone reaches Digest::SHA2, which CRuby loads at the
# first reference, and Digest(name) answers the class of that name.
require "digest"
p Digest::SHA2.hexdigest("abc")
p Digest::SHA2.hexdigest("abc", 384)
d = Digest::SHA2.new(512)
d << "ab" << "c"
p d.base64digest, d.digest_length, d.block_length
e = d.dup
e << "d"
p d == e, d.reset.inspect
begin
  Digest::SHA2.new(1)
rescue ArgumentError => err
  p err.message
end
p Digest(:MD5), Digest("SHA2").superclass
p Digest(:SHA256).hexdigest("a")
%i[MD5 SHA1].each { |n| p Digest(n).hexdigest("abc") }
begin
  Digest(:Nope)
rescue LoadError => err
  p err.message
end
