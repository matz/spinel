pairs = Enumerator.new { |y| y.yield 1, 2; y.yield 3, 4; y << [5, 6]; y.yield }
p pairs.inject([]) { |m, x| m << x }
nat2 = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
def acc(e) = e.inject(0) { |a, x| return a if x > 4; a + x }
p acc(nat2)
acc(["a"]) { |q| q } unless ARGV.size < 100

more = Enumerator.new { |y| y.yield(1, 2, 3); y.yield(4); y.yield; y << [5] }
p more.reduce { |memo, item| [memo, item] }
p acc([1, 2]) { |q| q }
