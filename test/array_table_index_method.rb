# A table of Integer rows behind a class's own `[]`: `t[i]` answers the row
# itself, which a caller reads, keeps in a local and stores an Integer into.
class Table
  attr_reader :rows
  def initialize(rows) = @rows = rows
  def [](i) = @rows[i]
  def sum_at(i) = self[i].sum
end

maps = 4.times.map { |i| ("abcdefgh" * 4)[i * 2, 4].bytes }
t = Table.new(maps)
row = t[1]
p row[2], t[2][0], t.rows[3], t.sum_at(0)
row[0] = 7
t[1][1] = 8
p t[1], maps[1].equal?(t[1])

# `[]` of other receivers beside it
h = { "k" => +"v" }
h["k"] << "w"
names = [+"a", +"b"]
names[1] << "c"
p h, names

# a store of another kind that never runs leaves the program as it is
class Guarded
  def initialize(rows) = @rows = rows
  def [](i) = @rows[i]
  def odd
    self[0] << "s" if @rows.size > 5
    @rows[0][0] = :k if @rows.size > 5
  end
end
g = Guarded.new([1, 2].map { |i| [i, i] })
g.odd
x = g[1]
x << 1.5 if x.size > 8
p g[0], x
