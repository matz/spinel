# The eight-pattern limit is the target's: a forwarder of another name keeps the refusal too.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def center(...) = to_str.delete(...)
end
p S.new("abc").center("a")
p S.new("abc").center("a", "b", "c", "d", "e", "f", "g", "h", "i")
