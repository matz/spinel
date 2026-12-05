class Shape
  attr_reader :name, :size
  def initialize(name = +"", size = 79) = (@name = name; @size = size)
end
class Square < Shape
  def initialize(name = String.new, size = 79) = super(name, size)
  def Square.make(size) = new(String.new("sq"), size)
end
