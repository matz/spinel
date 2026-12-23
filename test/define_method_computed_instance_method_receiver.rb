# define_method(:m, e.instance_method(:x)) in a class body, e a value the
# compiler does not name (read out of a mixed Array): where e is the class
# itself, a class above it or a module with an x, m is a copy of that x.
class P
  def y(a) = a + 1
  define_method(:k, [self, 1][0].instance_method(:y))
  vals = { me: self }
  define_method(:j, vals[:me].instance_method(:y))
end
p P.new.k(1)
p P.new.j(5)
p P.instance_method(:k).owner
p P.new.respond_to?(:j)

class C < P
  def y(a) = a * 10
  define_method(:up, [superclass, 1][0].instance_method(:y))
  define_method(:own, [self, 1][0].instance_method(:y))
  r = [superclass][0]
  if r.equal?(P)
    define_method(:pick, P.instance_method(:y))
  elsif r.equal?(C)
    define_method(:pick, C.instance_method(:y))
  else
    define_method(:pick, r.instance_method(:y))
  end
end
p C.new.up(2), C.new.own(2), C.new.pick(2)

module Minus
  def y(a) = a - 1
end
class D
  define_method(:k, [Minus, 1][0].instance_method(:y))
end
p D.new.k(2), D.instance_method(:k).owner
