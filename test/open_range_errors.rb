# A Range with neither end, (nil..) or (nil..nil), is refused by its begin.
# first(n) and take(n) read the nil as an Integer, and size answered Infinity.
# (Which end minmax names depends on the C compiler CRuby was built with.)
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError, RangeError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
r = (nil..)
def size_of(range) = range.size

try("first") { (nil..).first(2) }
try("first(0)") { (nil..nil).first(0) }
try("first of a local") { r.first(2) }
try("take") { (nil..).take(2) }
try("take(0)") { (nil..).take(0) }
try("take of a local") { r.take(2) }
try("size") { (nil..).size }
try("size of nil..nil") { (nil..nil).size }
try("size of a local") { r.size }
try("size of a parameter") { size_of(nil..) }
try("min") { (nil..).min }
try("max") { (nil..).max }
try("count") { (nil..).count }

# with one end written as nil
try("nil..3 size") { (nil..3).size }
try("nil..3 first") { (nil..3).first(1) }
try("nil..3 minmax") { (nil..3).minmax }
try("nil..3 max") { (nil..3).max }
try("1..nil size") { (1..nil).size }
try("1..nil count") { (1..nil).count }
try("1..nil first") { (1..nil).first(2) }
try("1..nil take") { (1..nil).take(2) }
try("1..nil min") { (1..nil).min }
try("1..nil max") { (1..nil).max }
try("1..nil minmax") { (1..nil).minmax }

# the end that is there is evaluated first
def an_end = (puts "end"; 3)
try("size, end") { (nil..an_end).size }
try("size, left out") { (..an_end).size }
try("min, end") { (nil..an_end).min }
try("max, begin") { (an_end..nil).max }
try("count, end") { (nil..an_end).count }
try("first, end") { (nil..an_end).first(1) }
try("size, begin") { (an_end..nil).size }

# a Float's methods on the size
try("size.nan?") { (nil..).size.nan? }
try("size.finite?") { (nil..nil).size.finite? }
try("size.infinite?") { (1..nil).size.infinite? }
try("size + 1.5") { (nil..).size + 1.5 }
try("left out") { (..3).size.nan? }
