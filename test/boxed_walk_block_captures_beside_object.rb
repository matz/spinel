# max_by, min_by, find_index and count with a block, on an element that may
# also be an object of the program's own: the block is handed to the run time
# as a proc, and what it stores into outside itself is kept.
class Pair
  def to_ary = [1, 2]
end
source = Enumerator.new do |y|
  y.yield 3
  y.yield 1, 2
  y.yield 5
end
boxed = [source, Pair.new, [4, 9, 2]]

seen = []
p boxed[0].max_by { |*a| seen << a; a.size }, seen
total = 0
p boxed[2].max_by { |x| total += x; -x }, total
low = []
p boxed[2].min_by { |x| low << x; x }, low
steps = 0
p boxed[2].find_index { |x| steps += 1; x == 9 }, steps
odd = []
p boxed[2].count { |x| odd << x if x.odd?; x > 2 }, odd
begin
  boxed[1].max_by { |x| total += x }
rescue NoMethodError => e
  puts e.message
end
p total
