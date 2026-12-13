# spinel: int64
# slice!(start, length) whose start plus length passes 2**63-1 raises
# ArgumentError; a shorter length clamps to the end. A Range clamps.
class Item
  def initialize(v) = @v = v
  def inspect = "I#{@v}"
end

def t(a, f, n)
  r = a.slice!(f, n)
  [r, a]
rescue ArgumentError => e
  [e.class, e.message]
end

big = 9223372036854775807
[[1, 2, 3], [1.5, 2.5, 3.5], ["a", "b", "c"], [1, "x", :y], [Item.new(1), Item.new(2), Item.new(3)]].each do |x|
  p t(x.dup, 1, big)
  p t(x.dup, 1, big - 1)
  p t(x.dup, 3, big - 3)
  p t(x.dup, 3, big - 2)
  p t(x.dup, -1, big - 2)
  p t(x.dup, -1, big - 1)
  p t(x.dup, 0, big)
  p t(x.dup, 4, big)
  p t(x.dup, -4, big)
  p t(x.dup, 1, -1)
  a = x.dup
  p a.slice!(1..big), a
end
