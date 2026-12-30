class SS < String; def ==(o) = true; end
class V
  def initialize(n) = @n = n
  def n = @n
end
s = SS.new("q")
[V.new(1), V.new(2)].each { |v| print(case v when s then 1 else 0 end, (v in ^s) ? 1 : 0) }
puts
v = V.new(3)
p(case v when s, "x" then 1 else 0 end)
p v.n
