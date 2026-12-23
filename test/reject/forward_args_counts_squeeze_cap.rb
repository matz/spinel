# squeeze is dispatched up to eight patterns too, those written ahead of the `...` counted.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def squeeze(...) = to_str.squeeze("a", ...)
end
p S.new("abc").squeeze("a")
p S.new("abc").squeeze("a", "b", "c", "d", "e", "f", "g", "h")
