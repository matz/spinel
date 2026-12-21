# The operands written ahead of the `...` count toward the eight patterns.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def center(...) = to_str.delete("a", ...)
end
p S.new("abc").center("a")
p S.new("abc").center("a", "b", "c", "d", "e", "f", "g", "h")
