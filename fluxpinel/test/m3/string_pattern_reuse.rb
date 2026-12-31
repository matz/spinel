s = "a.b.a\0b"
pattern = +"."
3.times do
  p s.scan(pattern), s.gsub(pattern) { |m| "[#{m}]" }, s.sub(pattern) { "!" }
end
s.scan(pattern)
saved = $~
pattern.replace("\0")
p s.scan(pattern), s.gsub(pattern) { "?" }
p saved[0], saved.begin(0), saved.regexp.source
p "aba".gsub("a") { |m| "xy".scan("y"); m.upcase }
p "café".scan("é"), "ab".scan("")
patterns = []
2.times { "a.b".gsub(".") { patterns << $~.regexp; "!" } }
p patterns[0].equal?(patterns[1])
