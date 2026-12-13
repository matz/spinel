# A call dispatched over a boxed receiver whose arms answer objects of
# subclasses of one class, where another value joins those subclasses to
# that class: each arm's object goes into the class-typed result.
class Shape
  def initialize(n) = @n = n
  def name = "shape#{@n}"
  def child = Shape.new(@n + 100)
end
class Sq < Shape
  def name = "sq#{@n}"
  def child = Ci.new(@n + 1)
end
class Ci < Shape
  def name = "ci#{@n}"
  def child = Sq.new(@n + 1)
end
def pick(i) = [Sq, Ci][i % 2].new(i)
def other(i) = i.odd? ? Sq.new(i) : Ci.new(i)
puts other(1).name
[0, 1].each do |i|
  c = pick(i).child
  puts c.name
end
