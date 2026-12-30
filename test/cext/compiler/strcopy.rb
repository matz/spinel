require_relative "strcopy"
s = +"héllo"
t = StrCopy.shared(s)
s << "!"
p s, t, t.equal?(s), t.encoding.name
t << "?"
p s, t
p StrCopy.slice(s, 1, 2), StrCopy.slice(s, s.bytesize, 0)
b = "a\xffb".b
p StrCopy.slice(b, 1, 1).bytes, StrCopy.shared(b).encoding.name
p StrCopy.bytes.bytes, StrCopy.bytes.encoding.name, StrCopy::LABEL
p StrCopy.slice("hé", 1, 1).bytes
p StrCopy.slice("z" * 1024 + "é", 1, 1025).bytesize
p StrCopy.shared("frozen".freeze).frozen?
