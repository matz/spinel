# spinel: gc-stress
# `&`, `|` and `^` on a String receiver that may be nil: NilClass answers
# them for nil (false, and the argument's truth); a String has none of them.
m = nil
m = "s" if ARGV.size > 99
p(m & 1)
p(m ^ 1)
p(m | "x")
p(m ^ nil)
p(m | false)
def id(v) = v
id("s")
p(id(nil) | "x")
p(id(nil) & "x")
s = "str"
s = nil if ARGV.size > 99
begin
  p(s & 1)
rescue NoMethodError => e
  p e.message
end
begin
  p(s ^ 1)
rescue NoMethodError => e
  p e.message
end
