class Pt
  attr_reader :x
  def initialize(x) = @x = x
  def ==(o) = o.is_a?(Pt) && o.x == @x
end
class Plain; end
def c1(a, b) = a <=> b
a = Pt.new(1); b = Pt.new(1); d = Pt.new(2)
q = Plain.new
p a <=> b, a <=> d, a <=> 5, q <=> q, q <=> Plain.new, q <=> nil
r = a <=> b
s = a <=> d
p r, s, r.nil?, s.nil?, [r, s], "#{r}#{s}", (s || 9), (r || 9), r == 0, s == nil
puts((a <=> b) ? "cmp" : "no")
puts((a <=> d) ? "cmp" : "no")
p c1(a, b), c1(a, d), c1(1, 2), c1("a", "b"), c1(q, 1), c1(nil, nil), c1(nil, 1)
p (a <=> b).class, (a <=> d).class
h = { k: (a <=> d) }
p h
x = (a <=> b)
x += 1 if x
p x
def ret(a, b)
  v = a <=> b
  return v if v
  :none
end
p ret(a, b), ret(a, d)
