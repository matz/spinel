# instance_variables of a class or module, named, held beside other values or
# asked on self: the class's own, in the order they were first assigned.
class Shape
  @sides = nil
  @name = "shape"
  p instance_variables
  def self.count = @count = (@count || 0) + 1
  def self.color = @color ||= :red
  def self.names = instance_variables
  def self.mapped = [1].map { instance_variables.size }
  class << self
    attr_accessor :tag
  end
  def of_class = self.class.instance_variables
end
class Square < Shape
  @side = 2
end
class Empty; end
module Tools
  @m = 1
  def self.names = self.instance_variables
end
class Point
  def initialize = @x = 1
end

p Shape.instance_variables, Tools.names, Empty.instance_variables
[Shape, Square, Empty, Tools, Point.new, 3, nil].each { |k| p k.instance_variables }
Shape.color
Shape.count
Square.count
p Shape.names, Square.names, Shape.mapped
p Square.new.of_class
k = [Shape, 1][0]
Shape.count
p k.instance_variables, Shape.send(:instance_variables)
p k.instance_variables.map { |v| k.instance_variable_get(v) }

class Late
  @a = 1
  def self.set = @b = 2
end
l = [Late, 1][0]
l.instance_variable_set(:@z, 5)
p Late.instance_variables
Late.set
p l.instance_variables, Late.instance_variables.size
Shape.tag = 1
p Shape.instance_variables
