# spinel: reject-base-typed-receiver: whose class's initialize uses super, yield or block_given?
# A method that calls initialize, run on a receiver typed as the base
# class: the receiver may hold a subclass whose initialize calls super,
# which has no copy as a plain method, so the call is refused. Taking the
# base's type as only the base ran the base's initialize on a Sq.
class Shape
  def initialize(v) = @v = v
  def area = @v
  def reset(v) = (initialize(v); self)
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
puts shape(0).reset(5).area
