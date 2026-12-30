class S4
  def initialize(x) = (@x = x)
  def x = @x
end
o4 = S4.new(40)
require_relative "nested_inner"
class S4
  def y4 = @y4
  def set_y4(v) = (@y4 = v)
end
p o4.x
