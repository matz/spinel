require_relative "regflags"
[nil, 0, 1, 2, 4, 7].each do |flags|
  r = RegFlags.compile("a .", flags)
  p [r.source, RegFlags.options(r), r.match?("A\n"), r.frozen?]
end
p RegFlags.options(/abc/mix)
["a.b*c", "a b", "日.", "a\x00b", "a\t#b"].each do |s|
  q = RegFlags.quote(s)
  p [q.bytes, q.encoding.name, RegFlags.compile(q, 0).match?(s)]
end
q = RegFlags.quote("\xff.".b)
p q.bytes, q.encoding.name
q = RegFlags.quote("\xff.".dup.force_encoding("US-ASCII"))
p q.bytes, q.encoding.name
begin
  RegFlags.compile("a(", 0)
rescue RegexpError => e
  p e.class
end
s = +"plain"
q = RegFlags.quote(s)
q << "!"
p s, q, s.encoding.name, q.encoding.name
["\u65e5".b, "\xff".b, "abc".b].each do |b|
  [nil, 0, 16, 32].each do |flags|
    r = RegFlags.compile(b, flags)
    p [r.encoding.name, r.fixed_encoding?, RegFlags.options(r)]
  end
end
