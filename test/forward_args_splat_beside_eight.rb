# A caller that spreads a splat beside a literal call with eight patterns, the most that is dispatched
class S < String
  def delete(...) = to_str.delete(...)
  def squeeze(...) = to_str.squeeze("a-z", ...)
end
s = S.new("aabbccdd")
p s.delete(*%w[a b])
p s.delete("a", "a", "a", "a", "a", "a", "a", "a")
p s.squeeze(*%w[a-c])
p s.squeeze("a", "a", "a", "a", "a", "a", "a")
