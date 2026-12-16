# An Integer Range with a Float end (1..2.5, 1..Float::INFINITY) keeps the
# end wherever it is held: a local, a parameter, an instance variable, an
# Array. Its end readers, #inspect, ==, #hash, #step and % answer as
# CRuby's, beside Ranges with an Integer end through the same code.
def rd(r) = [r.end, r.last, r.size, r.count, r.to_s, r.inspect, r.include?(2), r.cover?(2.4), r === 3]
def stp(r) = r.step(1).first(3)
def blk(r)
  a = []
  r.step(1) { |v| a << v; break if a.size >= 3 }
  a
end
def pct(r) = (r % 2).first(2)
def walk(r)
  a = []
  r.each { |v| a << v; break if a.size >= 4 }
  a
end
def mk(e) = (1..e)

p rd(1..2.5), rd(1..3), rd(1...2.5), rd(1...3.0)
p rd(1..Float::INFINITY).first(4), rd(1..Float::INFINITY)[6..]
p rd(1..-Float::INFINITY)
p (1..2.5).max, (1..Float::INFINITY).max, (1..2.5).minmax
p stp(1..2.5), stp(1..3), stp(1..Float::INFINITY)
p blk(1..2.5), blk(1..3), blk(1..Float::INFINITY)
p pct(1..2.5), pct(1..3), pct(1..Float::INFINITY)
p walk(1..2.5), walk(1..3), walk(1..Float::INFINITY), walk(1...3.0)

r = (1..Float::INFINITY)
p r.end, r.last, r, r.first(3), r.size
p r == (1..), r.eql?(1..Float::INFINITY), r == (1..Float::INFINITY)
p r.hash == (1..Float::INFINITY).hash
p r.step(2).first(2), (r % 3).first(2)
p (1...Float::INFINITY).end, (1...Float::INFINITY)
begin
  p [1, 2, 3][r]
rescue RangeError => e
  p e.message
end

s = (1..2.5)
p s.step(1).to_a, s.step(0.5).first(2), s.bsearch { _1 >= 2 }
p mk(2.5).end, mk(2.5), mk(3).end
p [(1..2.5), (1..3), (1..Float::INFINITY)].map(&:end)
h = { (1..2.5) => :a, (1..Float::INFINITY) => :b }
p h[1..2.5], h[1..Float::INFINITY], h[1..]
@r = (1..2.5)
p @r.end, @r.last + 1
