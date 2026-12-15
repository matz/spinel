# out.append_as_bytes(src.byteslice(start, len)) appends the bytes the slice
# names, as the two calls do: a negative start counts from the end, a length
# past the end stops there, and a span byteslice answers nil for is
# append_as_bytes's TypeError. The source may be the String appended to.
def app(out, src, start, len)
  out.append_as_bytes(src.byteslice(start, len))
rescue TypeError, FrozenError => e
  "#{e.class}: #{e.message}"
end

src = "héllo wörld".b
out = String.new(encoding: Encoding::BINARY)
p app(out, src, 0, 3), app(out, src, -5, 2), app(out, src, 9, 100), app(out, src, 13, 1)
p app(out, src, 14, 1), app(out, src, -20, 2), app(out, src, 2, -1), app(out, src, 4, 0)
p out, out.bytesize, out.encoding

u = +"日本"
v = +"x"
p app(v, u, 0, 2).bytesize, v.encoding, v.valid_encoding?, app(v, u, 2, 4).bytesize
s = +"abcdef"
p app(s, s, 1, 3), app(s, s, -2, 10), s
p app("lit".freeze, src, 0, 1)
big = "z" * 40_000
o = +""
off = 0
while off < big.bytesize
  o.append_as_bytes(big.byteslice(off, 16_384))
  off += 16_384
end
p o.bytesize, o == big
# a bound that grows src: the slice is of src as the bounds left it
def grow(s, n) = (s << ("d" * 4096); n)
g = +"abc"
o = +""
o.append_as_bytes(g.byteslice(grow(g, 3), 3))
p o
# src&.byteslice with src nil: the argument is nil
g = nil
begin
  o.append_as_bytes(g&.byteslice(0, 2))
rescue TypeError => e
  p e.class
end
