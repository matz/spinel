# spinel: gc-minor
# A step that is no number answers a plain Enumerator, as CRuby's does: its
# size is nil, and the TypeError comes when it is walked, not at the call
e = (1..10).step("x")
p e.class, e.size, e.inspect
p((e.to_a rescue $!))
p((e.first rescue $!))
p((e.first(2) rescue $!))
p((e.each { } rescue $!))
p((e.map { _1 } rescue $!))
p((e.next rescue $!))
p((1..10).step(:s).class)

n = (1..10).step(nil)
p n.class, n.size, n.inspect
p((n.to_a rescue $!))

f = (1.0..2.0).step("x")
p f.class, f.size
p((f.to_a rescue $!))

g = 1.step(10, "x")
p g.class, g.inspect
p((g.to_a rescue $!))

pct = (1..10) % "x"
p pct.class, pct.inspect

x = "x"
h = (1..10).step(x)
p h.class
p(((1..10).step("x") { } rescue $!))

# a number keeps the arithmetic sequence
p (1..10).step(3).class, (1..10).step(3).to_a
