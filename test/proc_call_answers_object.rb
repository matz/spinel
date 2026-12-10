# A Proc whose call answers an object of the program's class links and
# answers it, in a program that asks nothing else of its classes: by call,
# by .() and by [], on a lambda and on a proc held in a local.

# a lambda's call
class Point
  def initialize(x) = @x = x
  def label = "point #{@x}"
end
def make_point(i) = ->(k) { Point.new(k) }.call(i)
puts make_point(1).label

# .() and []
class Cell
  def initialize(x) = @x = x
  def label = "cell #{@x}"
end
def cell_paren(i) = ->(k) { Cell.new(k) }.(i)
def cell_index(i) = ->(k) { Cell.new(k * 10) }[i]
puts cell_paren(2).label, cell_index(3).label

# a proc in a local
class Tile
  def initialize(x) = @x = x
  def label = "tile #{@x}"
end
mk = proc { |k| Tile.new(k) }
puts mk.call(4).label
