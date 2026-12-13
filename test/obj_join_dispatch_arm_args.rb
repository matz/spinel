# A call dispatched over a boxed receiver whose arms answer objects of
# subclasses of one class, where another value joins those subclasses to
# that class: each arm's object goes into the class-typed result.
class Shape
  def initialize(n) = @n = n
  def name = "shape#{@n}"
  def child(k) = Shape.new(@n + k)
end
class Sq < Shape
  def name = "sq#{@n}"
  def child(k) = Ci.new(@n + k)
end
class Ci < Shape
  def name = "ci#{@n}"
  def child(k) = Sq.new(@n + k)
end
def pick(i) = [Sq, Ci][i % 2].new(i)
def other(i) = i.odd? ? Sq.new(i) : Ci.new(i)
puts other(1).name
[0, 1].each do |i|
  c = pick(i).child(1)
  puts c.name
end
