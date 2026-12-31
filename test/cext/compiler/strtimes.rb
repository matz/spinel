require_relative "strtimes"
p StrParts.repeat("a\0b", 2), StrParts.repeat("é", 0)
p StrParts.repeat("é".b, 2).encoding.name
[-1, "x"].each do |n|
  begin
    StrParts.repeat("ab", n)
  rescue ArgumentError, TypeError => e
    p e.class, e.message
  end
end
p StrParts.split("a,b,,c,,", ",")
p StrParts.split("  a b\tc  ", " ")
p StrParts.split("hé日本", "")
p StrParts.split("", ",")
p StrParts.split("a\0b::c", "::")
class Count
  def to_int = 2
end
p StrParts.repeat("ab", Count.new)
s = StrParts.repeat("abc", 0)
p s.frozen?
s << "ok"
p s
p StrParts.split("a,b".b, ",").first.encoding.name
