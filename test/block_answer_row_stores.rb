# A store into a row that a map's or an Array.new's block built: where the
# row is a new Array a call answers, and the store puts in an element of
# another kind, the row is built as the general Array.

b = [[1], [2]].map { |r| r.map { |x| x + 1 } }
b[0] << "s"
p b

b = [1, 2].map { |i| [3, 4].select { |x| x > i } }
b.each { |r| r << :s }
p b

b = [1, 2].map { |i| [3.5, 1.5].sort }
b.first.push(nil, "s")
p b

b = [1, 2].map { |i| "ab".bytes }
b[1][0] = "s"
p b

b = 2.times.map { |i| (1..3).map { |x| x * i } }
b.last.unshift([])
p b

# the row in a local of the block
b = [1, 2].map { |i| q = [3, 4].map { |x| x * i }; q }
b[0] << "s"
p b

# in a method, and out of it
def rows(a) = a.map { |r| r.sort }
b = rows([[2, 1], [3]])
b[0] << "s"
p b
def chain(a) = a.map { |r| r.sort }.map { |r| r << "s" }
p chain([[2, 1], [3]])

# the table in an ivar, and an Array.new's block
class Board
  attr_reader :rows
  def initialize(n) = @rows = Array.new(n) { |i| [3, 4].map { |x| x + i } }
  def mark = @rows[0][1] = "s"
end
o = Board.new(2)
o.mark
p o.rows

# a copy of the table holds the same rows
T = [[1], [2]]
b = T.map { |r| r.map { |x| x } }
c = b.dup
c[0] << "s"
d = b.to_a.clone
d[1] << "t"
p b, c, d

# a store that fits leaves the rows as they are
b = [[1], [2]].map { |r| r.map { |x| x + 1 } }
b[0] << 7
p b

# a row a next leaves the block with
b = [1, 2].map { |i| next "ab".bytes if i == 1; "cd".bytes }
b[0] << "s"
p b
b = (1..3).map { |i| next if i == 2; next(i == 1 ? "ab".bytes : [1.5].sort) if i != 3; [3] }
b[0] << "s"
p b
b = Array.new(2) { |i| next [3, 4] if i == 1; [5].map { |x| x } }
b[1] << "s"
p b
