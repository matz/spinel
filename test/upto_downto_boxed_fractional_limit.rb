# Integer#upto and #downto with a limit held in a value of more than one
# kind: a Float or Rational limit is compared as it is, so the walk stops
# at its floor going up and its ceiling going down.

r = []
5.downto([2.5, "x"][0]) { |i| r << i }
p r
r = []
-5.upto([-1.3, "x"][0]) { |i| r << i }
p r
r = []
5.downto([2.5r, "x"][0]) { |i| r << i }
p r
r = []
-5.upto([-3r / 2, "x"][0]) { |i| r << i }
p r
r = []
1.upto([2.5, "x"][0]) { |i| r << i }
p r
r = []
-1.downto([-2.5, "x"][0]) { |i| r << i }
p r
r = []
1.upto([3, "x"][0]) { |i| r << i }
p r
r = []
3.downto([3.0, "x"][0]) { |i| r << i }
p r
r = []
1.upto([0.5, "x"][0]) { |i| r << i }
p r

def lim(v) = v
lim("x") if ARGV.size > 99
r = []
4.downto(lim(1.75)) { |i| r << i }
p r
p((1.upto(["x", 1][0]) { } rescue $!))
p((1.upto([nil, 1][0]) { } rescue $!))
p((1.downto([:s, 1][0]) { } rescue $!))
p((1.upto([[1], 1][0]) { } rescue $!))
