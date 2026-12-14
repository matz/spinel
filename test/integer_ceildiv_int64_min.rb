# spinel: int64
# Integer#ceildiv answers a quotient that fits in the word without a
# false overflow: -2**63 by 1, and any dividend by -2**63.
def poly(x) = x
m = -9223372036854775807 - 1
mx = 9223372036854775807
p m.ceildiv(1)
p m.ceildiv(m)
p 5.ceildiv(m)
p(-5.ceildiv(m))
p mx.ceildiv(m)
p poly(m).ceildiv(poly(1))
p poly(5).ceildiv(poly(m))
[1, 2, -2, 3, -3, mx, m].each do |d|
  p [m.ceildiv(d), mx.ceildiv(d), 7.ceildiv(d), -7.ceildiv(d), 0.ceildiv(d)]
end
p((m.ceildiv(0) rescue $!))
p 7.ceildiv(2.5)
p((2**64).ceildiv(3))
