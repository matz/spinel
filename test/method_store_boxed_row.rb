# A storing Method taken on an element iterator's row, whose Arrays or Hashes
# the store widens: it is the row's, whatever kind the row became.
a = [[1, 2], [3]]
a.each { |r| r.method(:map!).call(&:to_s) }
p a
b = [[1, 2], [3]]
b.each { |r| r.method(:map!).call { |x| x + 1 } }
p b
c = [[1, 2], [3]]
c.each { |r| r.method(:push).call("s") }
p c
d = [[1.5], [2.5, 3.5]]
d.each { |r| r.method(:fill).call(:z) }
p d
e = { k: [1, 2], l: [3] }
e.each_value { |r| r.method(:map!).call { |x| [x] } }
p e
f = [{ "a" => 1 }, { "b" => 2 }]
f.each { |h| h.method(:store).call(:c, "v") }
p f
g = [[1, 2], [3]]
g.each { |r| r.method(:map!).call { |x| x * 1.5 } }
p g
# a row the store leaves as it is
h = [[3, 1], [2]]
h.each { |r| r.method(:sort!).call; r.method(:push).call(9) }
p h, h.map { |r| r.method(:sum).call }
