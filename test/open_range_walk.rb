# Enumerable methods over an endless Range read as many members as they need:
# map, select, ... with a block end where the block does. They listed the
# members first, which raised a RangeError or a NotImplementedError.
p((1..).map { |x| break x * 10 if x > 3; x })
p((1..nil).collect { |x| break x * 10 if x > 3; x })
p((1...).select { |x| break x if x > 4; x.even? })
p((1..).filter { |x| break if x > 4; true })
p((1..).find_all { |x| break [x, :all] if x > 4; true })
p((1..).reject { |x| break x if x > 5; true })
p((1..).sort_by { |x| break x if x > 6; -x })
p((1..).uniq { |x| break x if x > 7; x % 2 })
class Num < Numeric   # (brings in an eql? the program did not write)
end

r = (5..)
seen = []
p(r.map { |x| seen << x; break seen.size if x == 9; next 0 if x.odd?; x })
p seen

def first_square_over(n)
  (1..).map { |i| return i * i if i * i > n; i }
end
p first_square_over(50)

begin
  (1..).map { |x| raise ArgumentError, "at #{x}" if x == 3; x }
rescue ArgumentError => e
  p e.message
end
p(catch(:done) { (1..).select { |x| throw :done, x if x == 4; true } })
p((1..).map { break it if it > 2; it })
p((1..).map { break _1 if _1 > 2; _1 })
p(("a"..).map { |s| break s if s.size > 1; s })
p((1..).map { |x| break (1..3).map { |y| x * y } if x == 2; x })

begin
  (1.5..).map { |x| break x }
rescue TypeError => e
  puts e.message
end

p((1..).map.with_index { |x, i| break [x, i] if i > 2 })
p((1..).select.with_index(5) { |x, i| break [x, i] if i > 7 })
p((1..).each_slice(2) { |a, b| break [a, b] if a > 3 })
p((1..nil).each_cons(2) { |x| break x if x[0] > 3 })
p((1..).zip([1, 2]) { |x| break x if x[0] > 2 })
p((1..).inject(10) { |a, x| break a if x > 3; a + x })
p((1..).reduce(10) { |a, x| break a if x > 4; a + x })
p((1..).sum { |x| break "sum #{x}" if x > 3; x })
p([(1..).any?, (1..).any?(4), (1..).any?(3..5), (1..).none?, (1..).none?(4)])
p([(1..).all?(1), (1..).all?(1..9), (1..).one?, (1..).one?(Integer), (1..).find_index(4)])
p r.each_slice(3) { |x| break x }
p(("a"..).each_slice(2) { |x| break x })

# one with no begin cannot be walked
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError => e
  puts "#{name}: #{e.message}"
end
try("map") { (nil..).map { |x| x } }
try("select") { (nil..nil).select { |x| x } }
try("sort_by") { (..3).sort_by { |x| x } }
try("uniq") { (..3).uniq { |x| x } }
try("each_slice") { (..3).each_slice(2) { |x| x } }
try("each_cons") { (nil..3).each_cons(2) { |x| x } }
try("zip") { (..3).zip([1]) { |x| x } }
try("inject") { (..3).inject(1) { |a, x| a + x } }
try("sum") { (..3).sum { |x| x } }
try("any?") { (..3).any? }
try("all?") { (..3).all?(1) }
try("find_index") { (..3).find_index(1) }
try("with_index") { (..3).map.with_index { |x, i| x } }

# one with an end, or read by an Enumerator, is as it was
p((1..3).map { |x| x * 2 })
p((1..).lazy.map { |x| x * 2 }.first(2))
p((1..3).any?, (1..3).each_slice(2) { |x| x }, (1..3).inject(4) { |a, x| a + x })
