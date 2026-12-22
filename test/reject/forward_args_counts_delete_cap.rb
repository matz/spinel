# A splat into delete is dispatched up to eight patterns: a call with more is refused.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def delete(...) = to_str.delete(...)
end
p S.new("abc").delete("a")
p S.new("abc").delete("a", "b", "c", "d", "e", "f", "g", "h", "i")
