# A caller that spreads a splat does not hide another whose literal patterns pass the limit.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def delete!(...) = to_str.delete!("a", ...)
end
p S.new("abc").delete!("a", "a", "a", "a", "a", "a", "a", "a")
p S.new("abc").delete!(*%w[a b])
