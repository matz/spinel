class Pt; attr_reader :v; def initialize(v) = (@v = v); end
l = ->(q) { q = 5; p q }
l.call(Pt.new(1))
l.call(3)
l.call("s")
m = ->(q) { q = 2.5; q }
p m.call(Pt.new(1))
p m.call(7)
n = ->(q) { q += 1; q }
p n.call(1)
p (n.call(Pt.new(1)) rescue $!.class)
o = proc { |q, r| q = r if q.nil?; [q, r] }
p o.call(nil, Pt.new(2)).map(&:class)
p o.call(1, 2)
def y; yield Pt.new(1); yield 5; end
y { |q| q = q.is_a?(Integer) ? q + 1 : 0; p q }
t = ->(q) { q = q.to_s; q }
p t.call(1), t.call(:a), t.call(Pt.new(1)).class
u = ->(q) { q = nil; q }
p u.call(Pt.new(1)), u.call(1)
w = ->(q = 3) { q = q * 2; q }
p w.call, w.call(Pt.new(1)).class rescue p $!.class
