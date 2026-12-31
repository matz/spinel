require_relative "strappend"
class Suffix
  def to_str = "é"
end
s = +"a"
p StrAppend.append(s, "b\0c").equal?(s), s
p StrAppend.buffer(s, s)
p StrAppend.append(s, Suffix.new)
begin
  StrAppend.append(s, 65)
rescue TypeError => e
  p e.message
end
begin
  StrAppend.buffer("abc".freeze, "d")
rescue FrozenError => e
  p e.class
end
