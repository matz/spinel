# `t[i][j] = v` where t's class has its own `[]`: the store goes into what
# that `[]` answers.
class Table
  def initialize(rows) = @rows = rows
  def [](i) = @rows[i]
end
t = Table.new([["a", 2], [3, :z]])
t[1][1] = 8
t[0][0] += "b"
t[0][5] ||= 4
p t[0], t[1]
t[0][0..1] = 7
t[0][1, 0] = [6]
p t[0]

class Keyed
  def initialize(h) = @h = h
  def [](k) = @h[k]
end
h = Keyed.new({ a: { b: 1 }, "s" => [1, "x"], 2 => ["i", 1] })
h[:a][:b] = "n"
h["s"][0] = :q
h[2][1] = 2.5
p h[:a], h["s"], h[2]

# an Array's subclass keeps its own slots
class Rows < Array
end
r = Rows.new
r << [1, "a"] << [2, "b"]
r[1][0] = :set
p r[1]
