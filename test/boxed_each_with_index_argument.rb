# each_with_index hands its argument on to each. With a block argument beside
# it, `t.each_with_index(n, &b)`, the block lost the index.
class Rows
  include Enumerable
  def each(n = 2)
    n.times { |i| yield "r#{i}" }
  end
end
def walk(t, n, &b) = t.each_with_index(n, &b)
def splat(t, *a, &b) = t.each_with_index(*a, &b)
held = [Rows.new, [5, 6]]
walk(held[0], 2) { |x, i| p [x, i] }
splat(held[0], 2) { |x, i| p [x, i] }
held.each { |t| splat(t) { |x, i| p [x, i] } }
