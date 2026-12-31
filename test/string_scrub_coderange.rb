def scrub_bytes(s, replacement)
  p s.scrub(replacement).bytes
rescue ArgumentError, Encoding::CompatibilityError => e
  p e.class.name
end

bad = "\x80".dup.force_encoding("UTF-8")
scrub_bytes(["a"].pack("m"), bad)
scrub_bytes(["a"].pack("M"), bad)
scrub_bytes(["a"].pack("u"), bad)
scrub_bytes(["a", 255].pack("mC"), bad)

s = [255].pack("C").force_encoding("UTF-8")
p s.valid_encoding?
scrub_bytes(s.b, "é")
t = [255].pack("C").force_encoding("UTF-8")
p t.length
scrub_bytes(t.b, "é")

src = [255].pack("C")
dst = "abc".dup.force_encoding("US-ASCII")
dst.replace(src)
scrub_bytes(src, "é")
scrub_bytes(dst, "é")
encoded = ["a"].pack("m0")
p [encoded.encoding.name, encoded.scrub(bad).encoding.name, encoded.scrub { "?" }.encoding.name]
