# An each whose yields pass two values at one site and three at another: each
# element holds the values its own yield passed, none padded with nil.
class Grow
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4, 5
    self
  end
end
class Blocky
  include Enumerable
  def each(&block)
    block.call(1, 2, 3)
    block.call(4, 5)
    self
  end
end

# and one whose yields pass none at one site and one at another
class Quiet
  include Enumerable
  def each
    yield
    yield 1
    self
  end
end

[Grow.new, Blocky.new].each do |g|
  p g.to_a
  p g.filter_map { |*a| a }
  p g.flat_map { |*a| [a.size] }
  p g.count { |*a| a.size == 2 }
  p g.any? { |*a| a.size > 3 }
  p g.map { |*a| a }
  p g.map { |a, b, c = :none| [a, b, c] }
  p g.min_by { |e| -e.size }
  p g.group_by { |e| e.size }
  p g.each_with_index.to_a
  p g.inject { |a, b| a + b }
end

g = Grow.new
p g.to_a, g.first(2), g.select { |e| e.size == 2 }, g.sort_by { |e| -e.size }
p g.filter_map { |*a| a }, g.partition { |e| e.size == 3 }
for a in g do p a end

q = Quiet.new
p q.to_a, q.each_entry.to_a, q.map { |*a| a }, q.filter_map { |*a| a }
p q.flat_map { |*a| a }, q.select { |*a| true }, q.count { |*a| a.empty? }
p q.map { |a = :none| a }, q.any? { |*a| a.empty? }, q.min_by { |e| e.to_i }
