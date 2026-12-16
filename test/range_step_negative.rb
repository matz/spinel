# Range#step with a negative step walks DOWN from the begin, as CRuby 4.0
# does: (5..1).step(-1) yields 5, 4, 3, 2, 1, (1..5).step(-1) nothing, and
# an endless range -- (1..).step(-1), (1.5..).step(-1) -- yields forever,
# here until a break. The block forms enumerated nothing for a negative
# Integer step, and an endless Float range returned at once.

a1 = []; (1.5..).step(-1) { |v| a1 << v; break if a1.size >= 4 }; p a1
a2 = []; (1..).step(-1) { |v| a2 << v; break if a2.size >= 4 }; p a2
a3 = []; (3.0..1.0).step(-0.5) { |v| a3 << v }; p a3
a4 = []; (3.0...1.0).step(-0.5) { |v| a4 << v }; p a4
a5 = []; (1.0..3.0).step(-0.5) { |v| a5 << v }; p a5
a6 = []; (5..1).step(-1) { |v| a6 << v }; p a6
a7 = []; (5...1).step(-2) { |v| a7 << v }; p a7
a8 = []; (1..5).step(-1) { |v| a8 << v }; p a8
a9 = []; (1..5).step(2) { |v| a9 << v }; p a9
a10 = []; (1.0..2.0).step(0.5) { |v| a10 << v }; p a10
r = (6..2)
a11 = []; r.step(-2) { |v| a11 << v }; p a11
p (5..1).step(-1).to_a
p (5...1).step(-2).to_a
p (1..5).step(-1).to_a
p (3.0..1.0).step(-0.5).to_a
p((5..1).step(-1).map { |v| v * 2 })
b1 = []; (9..1).step(-3) { |v| b1 << v; break if v < 5 }; p b1
p((10..1).step(-4) { |v| })

# An Integer range with a Float end steps in Floats to that end as written,
# as CRuby's ruby_float_step does: a walk down stops at the last value not
# below it (-1.0 for -2.5), runs on to a break below -Float::INFINITY or
# -1e30, and never starts toward an end of Float::INFINITY.
inf = Float::INFINITY
c1 = []; (1..-inf).step(-2) { |v| c1 << v; break if c1.size >= 4 }; p c1
c2 = []; (1...-inf).step(-3) { |v| c2 << v; break if c2.size >= 3 }; p c2
c3 = []; (5..-2.5).step(-2) { |v| c3 << v }; p c3
c4 = []; (5...-3.0).step(-2) { |v| c4 << v }; p c4
p((1..inf).step(-2) { raise "unexpected yield" })
p (1...inf).step(-2).to_a
p (1..-inf).step(2).to_a
# The same walk sees an explicit Float bound or an omitted endpoint.
def walk_down(r)
  a = []
  r.step(-2) { |v| a << v; break if a.size == 2 }
  p a
end
walk_down(1..inf)
walk_down(1..)
walk_down(1..-inf)
p((2.0..inf).step(-2.5) { |v| p v })
q = (1..-1e30)
c5 = []; q.step(-2) { |v| c5 << v; break if c5.size >= 3 }; p c5
n = 0; (5..-2.5).step(-2) { n += 1 }; p n
# an infinite step down leaves an endless range's begin at once
d1 = []; (1..).step(-Float::INFINITY) { |v| d1 << v; break if d1.size > 2 }; p d1
d2 = []; (1.5..).step(-Float::INFINITY) { |v| d2 << v; break if d2.size > 2 }; p d2
# a same-name local of another method leaves this one's sole assignment
def other_w; w = 7; w; end
other_w
w = (1..2.5)
d3 = []; w.step(1) { |v| d3 << v }; p d3
