# map, each and flat_map with a block of one parameter over a program's
# Enumerable whose each yields two values, the object held in a local the
# program also writes a String (so boxed): the parameter takes the first value,
# as on the typed object; select and to_a keep the pair. The boxed walk packed
# every yield into an Array.
class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
  end
end
q = Pairs.new
q = "s" if ARGV.size > 99
p q.map { |x| x }
p q.map { |x, y| x + y }
p q.to_a
p q.select { |x| x }
p q.map { |*a| a }
p q.each_with_index.map { |x, i| [x, i] }
q.each { |x| p x }
q.each { |x, y| p [x, y] }
p q.flat_map { |x| [x] }
