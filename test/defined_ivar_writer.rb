class P
  attr_writer :i, :f, :s, :b, :n, :a
  def chk = [defined?(@i), defined?(@f), defined?(@s), defined?(@b), defined?(@n), defined?(@a)]
  def vals = [@i, @f, @s, @b, @n, @a]
end
x = P.new
p x.chk
x.i = 3
p x.chk
x.f = 1.5; x.s = "s"; x.b = false; x.n = nil; x.a = [1]
p x.chk, x.vals
class Q < P; def chk2 = defined?(@i); end
q = Q.new
p q.chk2
q.i = 0
p q.chk2
module W; attr_writer :m; def chk3 = defined?(@m); end
class R; include W; end
r = R.new
p r.chk3
r.m = 1
p r.chk3
class S
  attr_accessor :z
  def initialize(set) = (@z = 1 if set)
  def chk = defined?(@z)
end
p S.new(false).chk, S.new(true).chk
t = S.new(false)
t.z = nil
p t.chk
u = S.new(false)
u.send(:z=, 5)
p u.chk
v = S.new(false)
v.instance_variable_set(:@z, 2)
p v.chk
