# `@items.select(*a, &b)` where @items may be an object whose class has a
# method_missing: the call goes to the hook with its arguments, splat and
# block as written.
class Ghost
  def method_missing(n, *a, &b) = [n, a, b ? b.call(1) : nil]
  def respond_to_missing?(*) = true
end

class Box
  def initialize(items) = @items = items
  def sel(*a, &b) = @items.select(*a, &b)
  def mp(*a, &b) = @items.map(*a, &b)
end

p Box.new(Ghost.new).sel(7) { |x| x + 1 }
p Box.new(Ghost.new).mp
p Box.new([1, 2]).mp { |x| x * 3 }
