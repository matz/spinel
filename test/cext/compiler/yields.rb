require_relative "yields"
class Pairs
  def each
    yield 1, 2
    yield 3, 4
    :done
  end
end
p Yields.splat([]) { |*a| a }
p Yields.splat([1, "b", nil]) { |*a| a }
p Yields.splat([2, 3]) { |x, y| x + y }
out = []
p Yields.forward(Pairs.new) { |x, y| out << [y, x] }
p out
begin
  Yields.splat([1])
rescue LocalJumpError => e
  p e.message
end
p Yields.forward([1, 2, 3]) { |v| break v if v == 2 }
p Yields.forward(Pairs.new) { |*args| p args }
