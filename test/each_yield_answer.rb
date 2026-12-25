# What a program's each gets back from its yield: nil from a method that keeps
# its own books, the block's answer from one that only runs the block.
class Source
  include Enumerable
  def each
    a = yield(3)
    b = yield(1)
    puts "fed #{a.inspect} #{b.inspect}"
    self
  end
end

s = Source.new
p s.map { |x| x }
p s.select { |x| x > 1 }
p s.reject { |x| x > 1 }
p s.group_by { |x| x }
p s.partition { |x| x > 1 }
p s.sort_by { |x| x }
p s.min_by { |x| x }
p s.max_by { |x| x }
p s.minmax_by { |x| x }
p s.flat_map { |x| [x] }
p s.filter_map { |x| x }
p s.find_index { |x| x == 9 }
p s.count { |x| x }
p s.inject { |a, x| a + x }
p s.uniq { |x| x }
p s.tally
p s.to_a
p s.sort
p s.min
p s.zip([1, 2])
p s.sum
p s.grep(1)
p s.grep_v(1) { |x| -x }
s.each_with_index { |x, i| 7 }
s.each_slice(1) { |x| 7 }
s.each_slice(2) { |x| 7 }
s.each_cons(2) { |x| 7 }
s.each_with_object([]) { |x, a| 7 }
s.cycle(1) { |x| 7 }

# an Enumerator whose block reads the answer
def source = Enumerator.new { |y| r = y.yield(1); y << (r.nil? ? 2 : 99) }
p source.map { |x| x }
p source.select { |x| x }
p source.reject { |x| false }
p source.group_by { |x| x }
p source.partition { |x| x }
p source.sort_by { |x| x }
p source.min_by { |x| x }
p source.flat_map { |x| [x] }
p source.filter_map { |x| x }
p source.sum { |x| x }
p source.uniq { |x| x }
p source.inject { |a, x| a + x }
