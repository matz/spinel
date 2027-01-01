require_relative "strdump"
["", "a\n\"\#{x}\e", "héllo 日本", "a\xffb".b, "a\xffb", "a\0b"].each do |s|
  a = StrDump.show(s)
  b = StrDump.dump(s)
  p a, a.encoding.name, a.frozen?, b, b.encoding.name, b.frozen?
end
s = +"source"
t = StrDump.show(s)
t << "!"
p s, t
