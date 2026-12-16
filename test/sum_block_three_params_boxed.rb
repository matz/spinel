# sum with a block of more than two parameters on a receiver of more than
# one type spreads each element over all of them.
c = [[1, 2, 3]]
c = 1 if ARGV.size > 99
p c.sum { |a, b, w| w }
p c.sum { |a, b, w| p [a, b, w]; 0 }
p c.sum { |a, b, w, z| p [a, b, w, z]; 0 }
p c.sum(0.0) { |a, b, w| w }
d = [[1, 2, 3], [4, 5, 6]]
d = "s" if ARGV.size > 99
p d.sum { |a, b, w| a + w }
h = {a: 1, b: 2}
h = 1 if ARGV.size > 99
p h.sum { |k, v| v }
