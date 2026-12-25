# spinel: int64
require "set"
class P
  attr_reader :k
  def initialize(k) = (@k = k)
  def hash = @k.hash
  def eql?(o) = o.is_a?(P) && @k == o.k
  def inspect = "P#{@k}"
end
class Q
  def initialize(k) = (@k = k)
  def hash = 1
  def eql?(o) = o.is_a?(Q)
  def inspect = "Q"
end
s = Set.new((1..12).map { |i| P.new(i) })
p s.include?(P.new(5)), s.size, s.add?(P.new(6)), s.add?(P.new(60)).class
s.delete(P.new(3))
p s.size, s.include?(P.new(3)), s.to_a.first(4)
t = Set.new((1..10).to_a + [1.0, 2.0, "a", "a", :a, nil, [1], [1], 1..2, 1..2])
p t.size, t.include?(1.0), t.include?([1]), t.include?(1..2), t.include?("a")
a = [1]
u = Set.new((1..9).to_a)
u << a
a << 2
p u.include?([1, 2]), u.include?(a), u.size
u.reset
p u.include?([1, 2]), u.include?(a), u.size
q = Set.new((1..10).map { Q.new(1) })
p q.size
n = Set.new((1..9).to_a + [Float::NAN])
p n.include?(Float::NAN), n.size
nan = Float::NAN
n2 = Set.new((1..9).to_a + [nan]); n2 << nan
p n2.size, n2.include?(nan), n2.delete(nan).size
v = Set.new(1..20)
v.select! { |x| x.even? }
p v.size, v.include?(4), v.include?(5)
w = Set.new(1..20)
w.map! { |x| x % 10 }
p w.size, w.to_a
w2 = Set.new(1..12) | Set.new(8..15)
p w2.size, (Set.new(1..12) & Set.new(8..15)).to_a, (Set.new(1..12) - Set.new(3..10)).size, (Set.new(1..12) ^ Set.new(8..15)).size
p Set.new(1..12).subset?(Set.new(1..13)), Set.new(1..12) == Set.new((1..12).to_a.reverse)
x = Set.new(1..12); y = x.dup; y << 99
p x.size, y.size, x.include?(99)
class S2 < Set; end
z = S2.new(1..12)
p z.include?(3), z.class, z.map { |e| e }.size
x.each { |e| x.delete(e) if e > 6 } rescue p $!.class
p x.size
