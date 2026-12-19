# super_method of a Method captured on a value that may hold more than one
# class answers Kernel's method behind the class's own, and calls it, not
# the class's method again.
class Named
  def to_s = "named"
  def inspect = "named!"
end

class Base
  def to_s = "base"
end

class Leaf < Base
end

n = Named.new
n = 2 if ARGV.size > 99
sm = n.method(:to_s).super_method
p sm
p sm.call.start_with?("#<Named")
p n.method(:inspect).super_method.call.start_with?("#<Named")

l = Leaf.new
l = :x if ARGV.size > 99
p l.method(:to_s).super_method
p l.method(:to_s).super_method.call.start_with?("#<Leaf")
