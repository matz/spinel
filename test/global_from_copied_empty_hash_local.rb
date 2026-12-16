# A global given an empty Hash or Array through a copy of a local, when
# that copy is also written another class under a condition that does
# not hold, holds the container.
h0 = Hash.new(0)
h1 = h0
$g = h1
p $g
p $g.class
$g[:x] += 2
p $g, h0
h1 = 1 if ARGV.size > 99

k0 = Hash.new(5)
k1 = k0
$k = k1
p $k[:y]
k1 = "s" if ARGV.size > 99

a0 = []
a1 = a0
$a = a1
$a << 3
p $a, a0
a1 = 1 if ARGV.size > 99

m0 = {}
m1 = m0
m2 = m1
$m = m2
$m[:q] = 1
p $m
m2 = 2.5 if ARGV.size > 99
