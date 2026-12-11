# A call on an object typed by its base class, where a subclass gives the
# method another visibility, is checked against the object's own class:
# a private override refuses, a public override of a private method
# answers, and a protected override refuses a caller outside its class.

class B; def n = 0; end
class S1 < B; private def n = 1; end
class S2 < B; def n = 2; end
#: (Integer) -> B
def mk(i) = i.even? ? S1.new : S2.new
[0, 1].each { |i| begin; p mk(i).n; rescue NoMethodError => e; puts e.message; end }

# made private by name after the def
class C; def n = 0; end
class T1 < C; def n = 1; private :n; end
class T2 < C; def n = 2; end
#: (Integer) -> C
def mc(i) = i.even? ? T1.new : T2.new
[0, 1].each { |i| begin; p mc(i).n; rescue NoMethodError => e; puts e.message; end }

# private in the base, public in one subclass
class D; private def n = 0; end
class U1 < D; public def n = 1; end
class U2 < D; end
#: (Integer) -> D
def md(i) = i.even? ? U1.new : U2.new
[0, 1].each { |i| begin; p md(i).n; rescue NoMethodError => e; puts e.message; end }

# protected in a subclass: open to its own instances, not to a sibling's
class E
  def initialize(v) = @v = v
  def lt(o) = v < o.v
  protected def v = @v
end
class V1 < E; protected def v = @v * 10; end
class V2 < E; end
#: (Integer) -> E
def me(i) = i.even? ? V1.new(i) : V2.new(i)
p me(0).lt(me(1)), me(0).lt(me(2)), me(1).lt(me(3))
begin; p me(1).lt(me(2)); rescue NoMethodError => e; puts e.message; end
begin; me(1).v; rescue NoMethodError => e; puts e.message; end

# held in a typed Array and in an instance variable
class H
  # @rbs @b: B

  def initialize(b) = @b = b
  def go = @b.n
end
#: () -> Array[B]
def bs = [S2.new, S2.new]
xs = bs
xs << S1.new
xs.each { |x| begin; p x.n; rescue NoMethodError => e; puts e.message; end }
[S1.new, S2.new].each { |x| begin; p H.new(x).go; rescue NoMethodError => e; puts e.message; end }

# through self, a private method answers
class B; def via_self = n; end
p mk(0).via_self, mk(1).via_self
