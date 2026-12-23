# The method forwarded to must be one whose spread form works, whatever the forwarder's name.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def center(...) = to_str.count(...)
end
p S.new("abc").center("a")
p S.new("abc").center("a", "b")
