# a p of the program's may keep the class it is given
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
puts Forest.new(3).n
class Box
  def p(x) = (@k = x; nil)
  def k = @k
end
b = Box.new
b.p(Forest)
puts b.k.new("x").n
