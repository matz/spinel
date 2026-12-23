# A caller that spreads a splat does not hide another whose literal patterns pass the limit.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class S < String
  def squeeze!(...) = to_str.squeeze!("a", ...)
end
p S.new("abc").squeeze!(*%w[a b])
p S.new("abc").squeeze!("a", "a", "a", "a", "a", "a", "a", "a")
