require "delegate"
# a Delegator subclass of its own: __getobj__ / __setobj__ over an ivar
class Wrapper < Delegator
  def initialize(obj)
    super
    @calls = 0
  end
  def __getobj__
    @calls = (@calls || 0) + 1
    @obj
  end
  def __setobj__(obj) = @obj = obj
  def calls = @calls
end
class Point
  def initialize(x, y) = (@x, @y = x, y)
  def x = @x
  def y = @y
  def to_s = "(#{@x}, #{@y})"
  def shift(dx) = Point.new(@x + dx, @y)
end
w = Wrapper.new(Point.new(1, 2))
p w.x, w.y
puts w.shift(3).to_s
p w.calls > 0
p w.respond_to?(:shift), w.respond_to?(:calls), w.respond_to?(:nope)
p w.__getobj__.x
p(w != Point.new(1, 2))
