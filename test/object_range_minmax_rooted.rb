# spinel: gc-stress
# A Range of objects made in the call's receiver stays rooted while
# min and max compare its ends, whose <=> allocates.
class V
  include Comparable
  attr_reader :n
  def initialize(n); @n = n; end
  def <=>(o); o.is_a?(V) ? n <=> ("x".dup; o.n) : nil; end
  def succ; V.new((Object.new; n + 1)); end
  def inspect; "V#{n}"; end
end
def v(n) = V.new((Object.new; n))
p ("x".dup; (v(("x".dup; 1))..v((Object.new; 4))).max)
p ("x".dup; (v(("x".dup; 1))..v((Object.new; 4))).min)
p ("x".dup; (v(("x".dup; 5))..v((Object.new; 2))).max)
p ("x".dup; (v(("x".dup; 1))...v((Object.new; 4))).max)
def boxed(r) = r.max
p boxed(v(1)...v(4)), boxed(1...4)
