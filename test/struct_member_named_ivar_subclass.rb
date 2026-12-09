# A Struct method that writes an instance variable named as a member keeps
# it in the instance's own table for every class under the Struct too
Base = Struct.new(:x) { def store(v) = instance_variable_set(:@x, v) }
class Sub < Base; end
class Leaf < Sub; end

s = Sub.new(1)
s.store(2)
p s.instance_variable_get(:@x), [s, 0][0].instance_variable_get(:@x), s.x
p s.instance_variable_defined?(:@x), s.instance_variables

l = Leaf.new(3)
l.store(4)
p l.instance_variable_get(:@x), [l, 0][0].instance_variable_get(:@x), l.x, l

b = Base.new(5)
b.store(6)
p b.instance_variable_get(:@x), b.x

# the method on a class that subclasses the Struct
class Pt < Struct.new(:a)
  def keep(v) = instance_variable_set(:@a, v)
end
class Pt3 < Pt; end
q = Pt3.new(7)
q.keep(8)
p q.instance_variable_get(:@a), q.a, q.instance_variables

# a write on the subclass instance, read by the method it inherits
Gb = Struct.new(:x) { def get = @x }
class Gs < Gb; end
gs = Gs.new(1)
gs.instance_variable_set(:@x, 2)
p gs.get, gs.x, Gb.new(5).get
