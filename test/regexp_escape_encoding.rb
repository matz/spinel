# Escape and quote return a fresh US-ASCII string for seven-bit content.
["", "plain", "a.b", "\x00\n", "ascii".b, "\xff".b, "é", "é?"].each do |s|
  before = s.encoding.name
  escaped = Regexp.escape(s)
  p [escaped.bytes, escaped.encoding.name, Regexp.quote(s).encoding.name]
  p [escaped.equal?(s), s.encoding.name == before]
end
p Regexp.escape(:abc).encoding.name

# Escaping checks the source coderange before scrub sees its replacement.
text = ["c3a9"].pack("H*").force_encoding("UTF-8")
Regexp.escape(text)
p text.scrub("\x80").bytes
