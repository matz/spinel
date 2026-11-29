# map, select and their kin on a boxed endless Enumerator walk it one item
# ahead, as each does, so a block that breaks out stops it; a finite one,
# and an Array or a Hash in the same box, walk as before.
e = Enumerator.new { |y| i = 0; loop { y << (i += 7) } }
e = 2.5 if ARGV.size > 99
p e.map { |v| break v if v > 20; v }
p e.select { |v| break v if v > 20; true }
p e.reject { |v| break v if v > 30; false }
p e.filter_map { |v| break v if v > 20; v }
p e.each_with_index.first(2)
f = Enumerator.new { |y| y << 1; y << 2; y << 3 }
f = 2.5 if ARGV.size > 99
p f.map { |v| v * 2 }, f.select(&:odd?), f.map.with_index { |v, i| v + i }
g = [1, 2, 3].each
g = 2.5 if ARGV.size > 99
p g.map { |v| v + 1 }
h = { a: 1, b: 2 }
h = 2.5 if ARGV.size > 99
p h.select { |k, v| v > 1 }, h.reject { |k| k == :a }, h.find_all { |kv| kv[1] > 0 }
a = [[1, 2], [3, 4]]
a = 2.5 if ARGV.size > 99
p a.select { |x, y| y > 2 }, a.reject { |*r| r[0] == 1 }
e = Enumerator.new { |y| y.yield 1, 2; y.yield 3, 4; loop { y.yield 5, 6 } }
e = 2.5 if ARGV.size > 99
p e.select { |x, y| break [x, y] if x == 5; true }
