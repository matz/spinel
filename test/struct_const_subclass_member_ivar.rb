# A class under a constant written a Struct.new keeps an instance variable
# named like a member apart from the member, as the Struct's own methods
# do: `@b = 5` there sets the ivar, and the member b keeps its value.

S = Struct.new(:a, :b) do
  def set_a
    @a = 1
  end
end

class T < S
  def more
    @b = 5
    @y = 4
  end

  def bump
    @b += 1
  end

  def b_ivar = @b
end

class U < T
  def again
    @a = 9
  end
end

t = T.new(1, 2)
t.more
p [t.b, t.b_ivar, t.instance_variable_get(:@b), t.to_a]
t.bump
p [t.b, t.b_ivar]
t.set_a
p [t.a, t.instance_variable_get(:@a)]

u = U.new(7, 8)
u.again
p [u.a, u.instance_variable_get(:@a), u.to_a]

P = Struct.new(:x)
class Q < P
  def put = (@x = :ivar)
  def get = @x
end
q = Q.new(3)
q.put
p [q.x, q.get]

# defined? of a write to such an ivar is "assignment", the write not run;
# of a read, nil until it is set
class Q
  def defs = [defined?(@x = 1), defined?(@x += 1), defined?(@x ||= 1), defined?(@x &&= 1)]
  def def_read = defined?(@x)
end
q2 = Q.new(4)
p [q2.defs, q2.def_read, q2.x, q2.get]
class V < Struct.new(:a)
  def defs = [defined?(@a = 1), defined?(@a)]
end
p V.new(2).defs
