# cycle without a block on a Range literal with no end, or in a variable.
# first(n) raised a RangeError, and cycle(n) a NotImplementedError.
p (1..).cycle.first(3)
p (1..nil).cycle.take(2)
p (1..).cycle(nil).first(2)
p (1..).cycle(2).first(3)
p (1..).cycle(0).to_a
p [(1..).cycle.size, (1..).cycle(2).size, (1..).cycle(0).size]
p [(1..).cycle.inspect, (1..).cycle(2).inspect]
p (1..).cycle(2).next
r = (5..)
p r.cycle.first(3)
p r.cycle(2).first(3)
def head(range, n) = range.cycle.first(n)
p head(1.., 3)
p head(1..2, 5)

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError, ArgumentError => e
  puts "#{name}: #{e.message}"
end
try("beginless") { (..3).cycle.first(1) }
try("beginless twice") { (..3).cycle(2).first(1) }
r = (..3)
try("beginless, never") { [(..3).cycle(0).to_a, r.cycle(-1).to_a, (nil..).cycle(0).to_a] }
try("beginless, unread") { [(..3).cycle(2), r.cycle(2), (..3).cycle] }
try("negative") { (1..).cycle.first(-1) }

# one with both ends
p (1..2).cycle.first(5)
p (1..2).cycle(2).to_a
f = (1..3)
p f.cycle.first(4).sum
p (3..1).cycle.first(2)
