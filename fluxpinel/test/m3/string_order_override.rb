def order(a, b)
  [a < b, a <= b, a > b, a >= b]
end

s = +"a"
p order(s, "b")
def s.<=>(other) = 0
p order(s, "b"), order("a", "b"), s == "b"
def s.<=>(other) = nil
begin
  p s < "b"
rescue ArgumentError => e
  p e.message
end

class String
  alias regular_order <=>
  def <=>(other) = -regular_order(other)
end
p order("a", "b"), order("b", "a"), order("a", "a")
class String
  alias <=> regular_order
end
p order("a", "b")
