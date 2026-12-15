# map, select, reject, filter_map, inject, each_with_object, sum, each_slice,
# each_cons and each_entry on an Enumerator that runs code for each step take
# one step at a time whether or not the block breaks: the generator's code
# and the block's alternate, and a block that returns, throws or raises
# leaves an endless one.
e = Enumerator.new { |y| puts "gen 1"; y << 1; puts "gen 2"; y << 2; puts "gen 3"; y << 3 }
r = e.map { |x| puts "blk #{x}"; x * 2 }
p r
def first_big(e)
  e.map { |x| return x if x > 5 }
end
nat = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
p first_big(nat)
begin
  nat.map { |x| raise "stop at #{x}" if x == 3; x }
rescue => ex
  p ex.message
end
p catch(:done) { nat.map { |x| throw :done, x if x == 4 } }
p [1, 2, 3].each_slice(2).map { |a| a.sum }
p [4, 5].each_with_index.map { |x, i| x * i }
p (1..3).each_entry.map { |x| x + 1 }
p e.map { |x| x.to_s }

def gen3
  Enumerator.new do |y|
    puts "gen 1"; y << 1
    puts "gen 2"; y << 2
    puts "gen 3"; y << 3
  end
end
p gen3.select { |x| puts "sel #{x}"; x.odd? }
p gen3.filter { |x| x > 1 }
p gen3.find_all { |x| x < 3 }
p gen3.reject { |x| puts "rej #{x}"; x.odd? }
p gen3.filter_map { |x| puts "fm #{x}"; x * 2 if x > 1 }
p gen3.inject { |a, x| puts "inj #{x}"; a + x }
p gen3.inject(10) { |a, x| a + x }
p gen3.reduce(1) { |a, x| a * x }
p gen3.each_with_object([]) { |x, m| puts "ewo #{x}"; m << x }
p gen3.sum { |x| puts "sum #{x}"; x * 2 }
p gen3.sum(0.5) { |x| x }
p gen3.collect { |x| x.to_s }
gen3.each_slice(2) { |a| p a }
gen3.each_cons(2) { |a| p a }
r = gen3.each_entry { |x| puts "ee #{x}" }
p r.class
pairs = Enumerator.new { |y| y.yield 1, 2; y.yield 3, 4; y << [5, 6]; y.yield }
p pairs.map { |a, b| [b, a] }
p pairs.map { |x| x }
p pairs.select { |a, b| a }
p pairs.select { |x| x }
p pairs.reject { |a, b| a == 3 }
p pairs.filter_map { |a, b| b }
p pairs.each_with_object([]) { |(a, b), m| m << a }
p pairs.inject([]) { |m, x| m << x }
p pairs.each_entry.to_a
pairs.each_entry { |x| p x }
nat2 = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
def pick2(e) = e.select { |x| return x if x > 3; false }
p pick2(nat2)
def acc(e) = e.inject(0) { |a, x| return a if x > 4; a + x }
p acc(nat2)
def obj(e) = e.each_with_object([]) { |x, m| return m if x > 2; m << x }
p obj(nat2)
p catch(:t) { nat2.reject { |x| throw :t, x if x == 6 } }
p catch(:t) { nat2.filter_map { |x| throw :t, x if x == 7 } }
p catch(:t) { nat2.sum { |x| throw :t, x if x == 8; x } }
p catch(:t) { nat2.each_entry { |x| throw :t, x if x == 9 } }
p catch(:t) { nat2.each_slice(2) { |x| throw :t, x if x[0] == 5 } }
p catch(:t) { [1, 2].cycle.map { |x| throw :t, x if x == 2 } }
p catch(:t) { (1..).each_slice(2).map { |x| throw :t, x if x[0] == 5 } }

# an endless cycle straight under the call
a = [1, 2]
p(a.cycle.map { |x| break x if x == 2 })
p(a.cycle.select { |x| break x if x == 2 })
p catch(:t) { a.cycle.each_slice(2) { |x| throw :t, x } }
p catch(:t) { [1, 2].cycle.reject { |x| throw :t, x if x == 2 } }
p catch(:t) { [1, 2].cycle.inject { |m, x| throw :t, m + x if x == 2; m } }
p catch(:t) { [1, 2].cycle.sum { |x| throw :t, x if x == 2; x } }
p catch(:t) { [1, 2].cycle.filter_map { |x| throw :t, x if x == 2 } }
p [1, 2].cycle.each_with_index { |x, i| break [x, i] if i == 3 }
p [1, 2].cycle.take_while { |x| x < 2 }
p [1, 2].cycle.find { |x| x == 2 }
p [1, 2].cycle.with_index { |x, i| break [x, i] if i == 3 }
p [1, 2].cycle.each_cons(2) { |x| break x }
p [1, 2].cycle.find_index { |x| x == 2 }
p [1, 2].cycle.any? { |x| x == 2 }
p [1, 2].cycle.detect { |x| x > 1 }
p [1, 2].cycle(2).map { |x| x + 1 }
c = [1, 2].cycle
p catch(:t) { c.select { |x| throw :t, x if x == 2 } }
e2 = (1..).each_slice(2)
p catch(:t) { e2.map { |x| throw :t, x if x[0] == 5 } }
p catch(:t) { loop.map { |x| throw :t, 5 } }

# a held Enumerator of a container's own steps keeps its answers
held = [1, 2, 3].each_slice(2)
p held.map { |s| s.sum }
p [4, 5].each_with_index.select { |x, i| i == 1 }
p (1..4).each_cons(2).map { |x, y| x + y }
p 3.times.map { |i| i * 2 }
