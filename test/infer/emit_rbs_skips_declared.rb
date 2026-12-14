class Point
  @made = 0
  attr_accessor :x
  def initialize(x, y)
    @x = x
    @y = y
    Point.made += 1
  end
  def self.made = @made
  def self.made=(n)
    @made = n
  end
  def self.origin = new(0, 0)
  def sum = @x + @y
  def label(prefix) = "#{prefix}#{sum}"
  alias total sum
end
def twice(n) = n * 2
def half(n) = n / 2
pt = Point.new(1, 2)
pt.x = 3
puts pt.label("p")
puts pt.total
puts twice(pt.x)
puts half(Point.origin.sum)
puts Point.made
