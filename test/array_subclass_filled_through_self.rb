# what an Array subclass's method pushes into self comes out of the instance.
class Row
  def describe = "row"
end

class Grid < Array
  def add_row(r) = push(r)
end

g = Grid.new
g.add_row(Row.new)
g.each { |r| puts r.describe }
