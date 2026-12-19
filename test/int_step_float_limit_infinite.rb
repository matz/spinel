def m(l, s = 2) = 1.step(l, s) { |v| p v; break if v.abs > 3 }
m(Float::INFINITY)
m(4.5)
m(-Float::INFINITY, -2)
m(-Float::INFINITY)
m(Float::INFINITY, -1)
r = 0
2.step(7.0, 2) { |v| r += v }
p r
def n(l) = 1.step(l) { |v| p v; break if v > 2 }
n(Float::INFINITY)
