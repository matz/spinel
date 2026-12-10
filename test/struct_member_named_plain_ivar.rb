# A plain @x in a Struct's own method, x a member, is the instance's own
# ivar beside the member, as the reflective calls see it: it starts out
# nil, and a write to it leaves the member alone
S = Struct.new(:x) do
  def own = @x
  def put(v) = (@x = v)
  def bump = (@x = (@x || 0) + 10)
  def once = (@x ||= :first)
  def known? = defined?(@x)
end

s = S.new(1)
p s.own, s.known?
s.instance_variable_set(:@x, 2)
p s.own, s.instance_variable_get(:@x), s.x
p s.put(3), s.own, s.x, s.instance_variable_get(:@x), s.instance_variables
t = S.new(7)
p t.put(8), t.x, t.own, t
u = S.new(5)
p u.bump, u.bump, u.x, u.known?
w = S.new(6)
p w.once, w.once, w.x
b = [S.new(4), 0][0]
p b.own, b.put(:v), b.own, b.x, b

# the method on a class that subclasses the Struct, and on one under it
class Pt < Struct.new(:a, :b)
  def set_a(v) = (@a = v)
  def a_ivar = @a
  def sum = a + b
end
class Pt3 < Pt; end
q = Pt3.new(1, 2)
p q.a_ivar, q.set_a(9), q.a_ivar, q.a, q.sum, q.instance_variables
