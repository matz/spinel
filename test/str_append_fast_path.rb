b = +""
b << "abc" << "def"
p b, b.size, b.encoding
b << b
p b, b.bytesize
b << "é"
p b.size, b.bytesize, b.ascii_only?
b << "xyz"
p b, b.size, b.bytesize, b.valid_encoding?
c = +"日本"
c << "go" << c << "!"
p c, c.size
d = "raw".b
d << "txt"
p d, d.encoding, d.size
d << "\xFF".b << "end"
p d.bytesize, d.encoding
e = +""
40.times { |i| e << "ab" << i.to_s }
p e.size, e[0, 12], e[-6, 6], e.hash == (+"" << e).hash
f = +"x"
f.freeze
begin
  f << "y"
rescue => err
  p err.class
end
g = +"k"
h = { g => 1 }
g << "more"
p h.keys, g, h["k"]
s = +"a"
t = s
t << "bc"
p s, s.equal?(t), s.length
u = +""
u << "" << "q" << ""
p u, u.empty?, (u << "7").to_i
n = +"line"
n << "\n" << "two\0three" << "\t"
p n, n.bytesize, n.count("e")
