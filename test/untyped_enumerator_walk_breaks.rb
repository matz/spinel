# a block that breaks stops a walk of an endless Enumerator whose type only
# the run knows; the other values that reach the call answer as they did
def gen = Enumerator.new { |y| k = 0; loop { y << k; k += 1 } }
def walks(e)
  p e.each_slice(2) { |x| break x if x[0] > 2 }.is_a?(Array)
  p e.each_cons(2) { |x| break x if x[0] > 2 }.is_a?(Array)
  p e.sum { |x| break -x if x > 2; x }
  p e.sum(0.5) { |x| break -x if x > 2; x }
  p e.sort_by { |x| break x if x > 2; -x }
  p e.zip([7]) { |x| break x if x[0] > 2 }
  p e.uniq { |x| break x if x > 2; x.odd? }
  p e.inject { |x, y| break x if y > 2; x + y }
end
[gen, [1, 2].each, [1, 2, 1], 1..2, (1..), gen.with_index(1).map { |x, i| break [x, i] }].each { |e| walks(e) }
[gen, [4, 5]].each do |e|
  seen = []
  r = e.each_slice(2) do |x|
    seen << x
    next if x[0] < 3
    break seen
  end
  p r
end
n = 0
mk = -> { n += 1; [gen, 3][ARGV.size] }
p mk.call.each_cons(3) { |x| break x }, n
p mk.call.sort_by { |x| break x }, n

# the size each_slice and each_cons are given is converted and checked, and zip takes any other side
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
g = gen
t(1) { g.each_slice(0) { |x| break x } }
t(2) { g.each_cons(-1) { |x| break x } }
t(3) { g.each_slice(2.9) { |x| break x } }
t(4) { g.each_cons("2") { |x| break x } }
t(5) { g.each_slice(nil) { |x| break x } }
class Two; def to_int = 2; end
t(6) { g.each_slice(Two.new) { |x| break x } }
t(7) { g.each_cons(true) { |x| break x } }
b = [[1, 2, 3].each, [3, 4]]
b.each do |e|
  t(8) { e.each_slice(0) { |x| break x } }
  t(9) { o = []; e.each_slice(1.9) { |x| o << x; break if x == 9 }; o }
  t(10) { e.each_cons("2") { |x| break x } }
  t(11) { e.zip(1..3) { |x| break x if x[0] > 9 } }
  t(12) { o = []; e.zip([7, 8].each) { |x| o << x; break x if x[0] > 9 }; o }
  t(13) { e.zip(5) { |x| break x if x[0] > 9 } }
end
b << [0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7].each
t(14) { b.map { |e| e.sum { |x| break x if x > 9; x } } }
t(15) { b.map { |e| e.sum(0) { |x| break x if x > 9; x > 1 ? 1e16 : 1.0 } } }
sides = [[7, 8], 5..6]
b << gen
t(16) { b.map { |e| sides.map { |o| e.is_a?(Array) || o.is_a?(Array) ? e.zip(o) { |x| break x if x[0] > 1 } : 0 } } }

# (a step of several values is one item, whole)
MULTI_READ = Enumerator.new { |y| r = y.yield 5, 1; p r; y.yield 6, 2; y.yield; y.yield [7, 8]; nil }
MULTI = Enumerator.new { |y| y.yield 5, 1; y.yield 6, 2; y.yield; y.yield [7, 8]; nil }
[["read", MULTI_READ], ["plain", MULTI]].each do |n, g|
  e = [g, 3][0]
  puts n
  p e.sort_by { |x| break x }
  p e.sort_by { |x, y| break [y, x] }
  p e.zip([1]) { |x| break x }
  p e.sum { |x| break x }
  p e.sum(0) { |x| break x }
  p e.sum { |*x| break x }
  p e.each_slice(2) { |x| break x }
  p e.each_cons(2) { |x| break x }
  p e.uniq { |x| break x }
  p e.sort_by { |x| x.to_s }
  p e.sum { |x| x ? x[0] : 0 }
  p e.each_slice(2) { |x| p x }.class
  p e.uniq { |x| x }
end

# (a splat that turns out empty)
none = ARGV.dup
splatted = [Enumerator.new { |y| y << 5; y << 6; nil }, 3][ARGV.size]
p splatted.inject(*none) { |a, b| break [a, b] }
p splatted.reduce(*none) { |a, b| break [a, b] }
p splatted.sum(*none) { |a| break [a] }

# (and one of one value, over an endless one, and of a value the method refuses)
one = ARGV.empty? ? [2] : []
endless = [Enumerator.new { |y| i = 0; loop { y << (i += 1) } }, 3][ARGV.size]
p endless.sum(*one) { |x| break [:left, x] }
p endless.inject(*one) { |a, b| break [a, b] }
p endless.each_slice(*one) { |x| break x }
p endless.each_cons(*one) { |x| break x }
begin
  splatted.each_slice(*none) { |x| break x }
rescue ArgumentError
  p :raised
end
