# A call with a block on self runs the method of the object's own class where
# that class defined it after an object of it was made, and the top-level
# method for any other.
class P
end
class Q < P
end
class R < P
end
early = Q.new

def zz; yield 3; end
def ww(&b) = b.call(4)

class P
  def top = zz { |v| v + 1 }
  def own = ww { |v| v + 1 }
  def inner = [1, 2].map { |i| zz { |v| v * i } }
  def out = zz { |v| return v + 2 }
  def kept = tap { |v| p v.class }
end

class Q
  def zz; yield 30; end
  def ww(&b) = b.call(40)
  def tap; yield 50; self; end
end

[P.new, Q.new, R.new, early].each do |o|
  p [o.class, o.top, o.own, o.inner, o.out, o.kept.class]
end
