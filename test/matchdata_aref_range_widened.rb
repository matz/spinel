# MatchData#[] with a Range, or with a start and a length, on a MatchData
# held in a value that may be nil, and with a key that may be a Range:
# an Array of the groups.

md = /(.)(.)(\d+)(\d)/.match("THX1138.")
m = md
m = nil if ARGV.size > 99
p m[3..]
p m[1..2]
p m[1, 2]
p m[1...3]
p m[..1]
p m[-2..]
p m[10..]
p m[5..]
p m[-10..2]
p m[2..1]
p m[-2, 5]
p m[5, 1]
p m[6, 1]
p m[1, -1]
p m[-10, 2]
p m[0]
p m[-1]

# a key that may be a Range
r = (1..3)
r = nil if ARGV.size > 99
p m[r]
p md[r]
a = 1
a = nil if ARGV.size > 99
p m[a, 2]
p md[a, 2]

# a receiver of several classes, with named groups
n = /(?<x>a)(?<y>b)?/.match("ac")
q = n
q = 1 if ARGV.size > 99
p q[0..]
p q[1, 2]
p q["x"]
p q[:y]
