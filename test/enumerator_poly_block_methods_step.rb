# inject, sum, each_slice and each_cons with a block, on an Enumerator.new
# held in a local or parameter that may hold another value, walk the
# generator one step at a time as on a typed Enumerator: the steps
# alternate with the block, and an endless one ends where the block
# returns.

e = Enumerator.new { |y| puts "gen 1"; y << 1; puts "gen 2"; y << 2 }
e = nil if ARGV.size > 99
p e.inject(0) { |a, x| puts "blk #{x}"; a + x }
p e.sum { |x| puts "sum #{x}"; x }
p e.sum(10) { |x| x }
e.each_slice(1) { |x| puts "slice #{x}" }
e.each_cons(2) { |x| puts "cons #{x}" }

nat = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
def acc(e) = e.inject(0) { |a, x| return a if x > 4; a + x }
acc(nil) if ARGV.size > 99
acc() if ARGV.size > 99
p acc(nat)
p acc([1, 2, 3])
begin
  acc(nil) if ARGV.size < 99
rescue NoMethodError => ex
  p ex.message
end

def sm(e) = e.sum(0.0) { |x| x * 2 }
p sm([0.1, 0.2, 0.3])
p sm({a: 1}.each_value)

g = Enumerator.new { |y| y << 1; y << 2; y << 3 }
v = [g, [4, 5, 6], {k: 1}][ARGV.size]
v.each_slice(2) { |s| p s }
w = [{k: 1, j: 2}, g][ARGV.size]
w.each_slice(1) { |s| p s }
p w.inject([]) { |a, kv| a + kv }
