# Differing counts into another method of the builtin than the forwarder's name.
class S < String
  def center(...) = to_str.count(...)
end
p S.new("abc").center("a")
p S.new("abc").center("a", "b")
