# Range#% with a block on a Range held in a value of more than one type
# walks the members by the stride and answers the Range; any other value in
# it takes % as its own class answers it.
r = [(1..7), []][0]
x = r.%(3) { |i| p i }
p x
f = (1.0..2.0)
f = nil if ARGV.size > 99
p(f.%(0.5) { |i| p i })
def walk(r) = r.%(2) { |i| p i }
p walk(1..5)
p walk("<%d>")
[7, (1..7), "x%dy", (1.0..2.0)].each do |v|
  p(v.%(3) { |i| p [:blk, i] })
end
def mk(k) = (p :mk; [(1..4), 5][k])
p(mk(0).%(2) { |i| p i })
p(mk(1).%(2) { |i| p i })
n = [(1..7), nil][1]
p(n&.%(3) { |i| p i })
