# An Integer stored into a constant assigned from a method that returns a
# global or a class variable is stored into the source too: the constant
# and the source are one Array, as in CRuby.
$rows = ["e", "f"]
def rows = $rows
ROWS = rows
ROWS[1] = 3
p ROWS, $rows

class Table
  @@cells = ["g", "h"]
  def self.cells = @@cells
end
CELLS = Table.cells
CELLS[0] = 7
p CELLS, Table.cells

$names = ["i", "j"]
def names = $names
NAMES = names
Object.const_get(:NAMES)[1] = 9
p NAMES, $names

$counts = {1 => "k"}
def counts = $counts
COUNTS = counts
COUNTS[2] = 4
p COUNTS, $counts

$cols = ["l", "m"]
def cols = $cols
if ARGV.length > 5
  COLS = nil
else
  COLS = cols
end
COLS[1] = 5 if COLS
p COLS, $cols, COLS.nil?
