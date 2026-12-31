# Escape and quote return a fresh US-ASCII string for seven-bit content.
["", "plain", "a.b", "\x00\n", "ascii".b, "\xff".b, "é", "é?"].each do |s|
  before = s.encoding.name
  escaped = Regexp.escape(s)
  p [escaped.bytes, escaped.encoding.name, Regexp.quote(s).encoding.name]
  p [escaped.equal?(s), s.encoding.name == before]
end
p Regexp.escape(:abc).encoding.name
