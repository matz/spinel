# two MatchData of the same match are one Hash key, as their eql? and
# hash say: Hash lookup, uniq, tally and a Set read them by their match

m1 = "abc".match(/b/)
m3 = "abc".match(/b/)
m4 = "abd".match(/b/)
p m1.hash == m3.hash
p m1.eql?(m3)
p({m1 => 1}[m3])
p({m1 => 1}.key?(m3))
p({m1 => 1}[m4])
p [m1, m3].uniq.size
p [m1, m3, m4].uniq.size
h = {}
h[m1] = 1
h[m3] = 2
p h.size, h[m1]
p [m1, m3, m4].tally.values

# held beside other kinds of value
x1 = "xyz".match(/y/)
x2 = "xyz".match(/y/)
p x1.hash == x2.hash
p [x1, x2, 2].uniq.size
p({x1 => 1, 2 => 3}[x2])
x2 = [x2][0]
p x2.eql?(x1)
