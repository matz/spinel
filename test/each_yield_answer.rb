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
s.each_entry { |x| 7 }
p s.drop_while { |x| x > 1 }

# to_a and map over the Enumerator each_with_index answers
p s.each_with_index.to_a
p s.each_with_index.map { |x, i| x * i }
# its each hands back the block's answer
e = s.each_with_index
e.each { |x, i| 7 }

# a receiver known only at run time
[s, [4, 5]].each do |r|
  r.each_entry { |x| 7 }
  r.each_with_index { |x, i| 7 }
  p r.take_while { |x| x > 0 }
  p r.drop_while { |x| x > 3 }
  e = r.take_while
  p e.each { |x| true }
  e = r.drop_while
  p e.each { |x| false }
end

# an each that yields several values
class Pairs
  include Enumerable
  def each
    a = yield(1, 2)
    puts "fed #{a.inspect}"
    self
  end
end
t = Pairs.new
t.each_entry { |x| 7 }
t.each_with_index { |x, i| 7 }
t.each_with_index.each { |x, i| 7 }
t.each_with_object([]) { |x, a| 7 }
[t, [4]].each { |r| r.each_with_index { |x, i| 7 } }

# an each that stops at a true answer walks to its end
class Asker
  include Enumerable
  def each
    3.times { |i| return i if yield(i) }
    nil
  end
end
p Asker.new.drop_while { |x| x < 1 }
p Asker.new.each_with_index.to_a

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
