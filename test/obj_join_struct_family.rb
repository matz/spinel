# Two subclasses of one Struct stay boxed: a Struct's members are no
# plain object's, so the slot that sees both is not typed as the Struct.
Pt = Struct.new(:x)
class Pt2 < Pt
  def x2 = x * 2
end
class Pt3 < Pt
  def x2 = x * 3
end
s = [Pt2.new(1), Pt3.new(1)].map(&:x2)
p s
q = [Pt2.new(2), Pt3.new(2)]
p q.map { |e| [e.class, e.x, e.x2] }
