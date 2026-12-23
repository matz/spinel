# The forwarder's own `...` is no caller: the operands ahead of it count toward the eight patterns.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def delete(...) = to_str.delete("a", ...)
end
p S.new("abc").delete("a")
p S.new("abc").delete("a", "b", "c", "d", "e", "f", "g", "h")
