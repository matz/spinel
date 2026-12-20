# A String comparison converts an operand whose to_str takes only optional
# parameters, as it does one whose to_str takes none
class S
  def to_str(q = "str") = q
end
class K
  def to_str(*rest, up: false, **opts) = up ? "STR" : "str"
end
s = S.new
k = K.new
p "STR".casecmp(s), "STR".casecmp?(s), "abc".casecmp(s)
p "STR".casecmp(k), "str".casecmp?(k)
p "str" <=> s, "abc" <=> k, "zzz" > s
p "str".between?("abc", s)
