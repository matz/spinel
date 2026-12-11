# spinel: reject-base-typed-argument: whose class's initialize uses super, yield or block_given?
# The initialize call reached through a method's argument typed as the
# base class: the argument may hold a subclass whose initialize calls
# super, so the call is refused.
class Shape
  def initialize(v) = @v = v
  def area = @v
  def redo(o, v) = (o.send_init(v); o)
  def send_init(v) = initialize(v)
end
class Sq < Shape
  def initialize(s) = (super(s); @s = s * 10)
  def area = @s
end
class Tri < Shape
  def area = @v * 2
end
#: (Integer) -> Shape
def shape(i) = i.even? ? Sq.new(i + 2) : Tri.new(i + 2)
holder = Tri.new(0)
puts holder.redo(shape(0), 7).area
