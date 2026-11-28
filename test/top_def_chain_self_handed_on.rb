# A chain of top-level methods that hand their receiver on keeps that
# receiver alive across the allocations of the link that reads it, whether
# or not the links before it allocate, and across what the hand-off itself
# builds for the next link: a default it leaves to it, a rest, a **rest.

class O
  def initialize(tag) = @tag = tag
  def tag = @tag
end

def c3
  junk = Array.new(50) { |i| "s" * (i + 1) }
  [junk.size, tag, junk.map(&:size).sum]
end
def c2 = c3
def c1 = c2

# a link whose argument allocates
def d3(xs)
  junk = Array.new(20) { "t" * 30 }
  [xs.size, tag, junk.size]
end
def d2 = d3([1, 2, 3].map { |v| v.to_s * 40 })
def d1 = d2

# a link with an allocating default
def e2 = [tag, Array.new(10) { "u" * 20 }.size]
def e1(seed = Array.new(30) { "v" * 25 }) = e2

# a link of two statements
def f2 = [tag, "w" * 100]
def f1
  pad = Array.new(30) { "x" * 30 }
  f2 + [pad.size]
end

# main hands itself on too
def m2 = [self.inspect, Array.new(5) { "y" }.size]
def m1 = m2

# the hand-off fills an allocating default, keyword default, rest or **rest
def g2(a = (1..10).map { |i| "d#{i}" }) = [a.size, tag]
def g1 = g2
def h2(*r) = [r.size, tag, (1..10).map { |i| "h#{i}" }.size]
def h1 = h2
def r2(*r) = [r.sum, tag, (1..10).map { |i| "r#{i}" }.size]
def r1 = r2(1, 2, 3)
def p2(a, b = 2, *c) = [a, b, c, tag, (1..10).map { |i| "p#{i}" }.size]
def p1(x) = p2(x, 5, 6)
def k2(k: (1..10).map { |i| "k#{i}" }) = [k.size, tag]
def k1 = k2
def w2(**o) = [o.size, tag, (1..10).map { |i| "w#{i}" }.size]
def w1 = w2
def v1 = w2(a: 1, b: 2)
# ... or builds nothing
def a2(x, s) = [x, s, tag, (1..10).map { |i| "a#{i}" }.size]
def a1(x) = a2(x, :s)
def q2(x = 7) = [x, tag, (1..10).map { |i| "q#{i}" }.size]
def q1 = q2

p O.new(+"one").send(:c1)
p [O.new(+"two").send(:c1), O.new(+"three").send(:c1)]
p O.new(+"four").send(:d1)
p O.new(+"five").send(:e1)
p O.new(+"six").send(:f1)
p m1
o = O.new(+"seven")
p o.send(:c2), o.tag
3.times do |i|
  p O.new("g#{i}").send(:g1), O.new("h#{i}").send(:h1), O.new("r#{i}").send(:r1)
  p O.new("p#{i}").send(:p1, i), O.new("k#{i}").send(:k1), O.new("w#{i}").send(:w1)
  p O.new("v#{i}").send(:v1), O.new("a#{i}").send(:a1, i), O.new("q#{i}").send(:q1)
end
