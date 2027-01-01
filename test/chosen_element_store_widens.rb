# A store of another kind into the Array or Hash that a builtin chose out of
# an Array: max, min, max_by, find and their kin answer the element itself
a = [1]
b = [2, 3]
[a, b].max_by(&:sum) << "s"
[a, b].min << :t
p a, b

rows = [[1], [2, 3]]
rows.max_by(&:size) << "s"
rows.min_by(&:size).push(nil)
rows.find(&:any?) << 2.5
p rows

c = [1]
d = [2, 3]
[c, d].max { |x, y| x.size <=> y.size } << "s"
low, high = [c, d].minmax_by(&:size)
low << "low"
high << nil
p c, d

# held in a local, and of a Hash's values
e = [1]
top = [e, [0]].max_by(&:sum)
top << "s"
p e
h = { x: [1], y: [2, 3] }
h.values.max_by(&:size) << "s"
p h

# in a table of tables
f = [1]
g = [2, 3]
[[f], [g]].max_by(&:size).first << "s"
[[f], [g]].max_by { |r| r[0].size }[0] << "t"
p f, g

# of an instance variable
class Board
  attr_reader :rows
  def initialize = @rows = [[1], [2, 3]]
  def add(v) = @rows.max_by(&:size) << v
end
board = Board.new
board.add(4)
board.add("s")
p board.rows

# Hashes
i = { n: 1 }
j = { n: 2 }
[i, j].max_by { |r| r[:n] }[:s] = "s"
[i, j].find { |r| r[:n] == 1 }["k"] = [1]
p i, j
table = [{ n: 1 }, { n: 2, m: 3 }]
table.max_by(&:size)["k"] = [1]
table.min_by(&:size).store("j", nil)
p table
