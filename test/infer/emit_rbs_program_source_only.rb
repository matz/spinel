require "set"

class Set
  def total = sum
end

class Point
  def initialize(x)
    @x = x
  end

  def x = @x
end

def twice(n) = n * 2

p Process.pid > 0
p Set[1, 2].total
p Point.new(3).x
p twice(4)
