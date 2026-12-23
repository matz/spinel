# define_method(:m, e.instance_method(:x)) in a class body, e a value the
# compiler does not name (read out of a mixed Array): where e is the class
# itself, m is a copy of its x.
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
