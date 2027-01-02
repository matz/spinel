# A constant's table of objects whose copy is pushed to beside it: both are Arrays of the class, and the inference settles.
class Cell; end
CELLS = [Cell.new]
copy = CELLS.dup
copy << Cell.new
CELLS << Cell.new
CELLS.push(Cell.new)
p CELLS.size, copy.size

FROZEN = [Cell.new].freeze
more = FROZEN.dup
more << Cell.new
p FROZEN.size, more.size
