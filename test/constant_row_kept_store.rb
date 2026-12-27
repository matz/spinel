# A row of a constant's nested Array, read by its index into a constant, a
# global, a class or an instance variable, takes a store of another kind.
ROWS = [[1, 2], [3], [4], [5]]
CUR = ROWS[0]
CUR << "const"
$row = ROWS[1]
$row << :global
def add(x) = CUR << x
add(nil)
p ROWS, CUR, $row
class Grid
  TABLE = [[1, 2], [3], [4]]
  FIRST = TABLE[0]
  @@second = TABLE[1]
  def initialize = @third = TABLE[2]
  def self.first(x) = FIRST << x
  def self.second(x) = @@second.unshift(x)
  def third(x) = @third.concat([x, 2.5])
end
Grid.first("a")
Grid.second("b")
Grid.new.third("c")
p Grid::TABLE
class Index
  TABLE = [[1, 2], [3]]
  FIRST = TABLE[0]
  def self.set(x) = FIRST[1] = x
end
Index.set("set")
p Index::TABLE
# stores of the row's own kind
SAME = [[1, 2], [3]]
KEPT = SAME[0]
KEPT << 5
p SAME, KEPT.sum
