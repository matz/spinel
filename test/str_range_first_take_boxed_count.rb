# first(n) and take(n) on a String Range with a count in a boxed value: the
# Range's own row converts it, and a count too big for an Array raises.
s = "a".."c"
# Keep the count within a signed long but above the Array size limit
# on either word size. A larger Integer fails during conversion instead.
half = 1 << (1.size * 8 - 2)
n = [half - 1 + half, "x"][0]
p((s.first(n) rescue $!))
p((s.take(n) rescue $!))
p((s.first([-1, "x"][0]) rescue $!))
p((s.take([-1, "x"][0]) rescue $!))
p((s.first(["z", 1][0]) rescue $!))
p((s.first([2.7, "x"][0]) rescue $!))
p((s.first([nil, 1][0]) rescue $!))
m = [2, "x"][0]
p s.first(m), s.take(m), s.first([0, "x"][0])
e = ("a"..)
p e.first(m), e.take([3, :q][0])
p (("y".."ab").first([5, nil][0]))
