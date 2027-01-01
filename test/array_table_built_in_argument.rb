# An Array a map builds right where it is passed to a method or to `new` is
# the one a local would hold: rows of Integers or Floats, or objects.
class Grid
  attr_reader :rows
  def initialize(rows) = @rows = rows
  def at(i, j) = @rows[i][j]
end
g = Grid.new(3.times.map { |i| [i, i * i] })
p g.at(2, 1), g.at(1, 0)

def total(rows) = rows.sum { |q| q.sum }
p total(3.times.map { |i| [i, i * i] }), total([1, 2].collect { |i| [i] })

def add_row(rows) = rows << ["x"]
p add_row([1, 2].map { |i| [i, i] })

def first(rows) = rows[0]
p first([1, 2].map { |i| [i] }), first([1, 2].map { |i| ["s#{i}"] })

def whole(rows) = rows
p whole([1, 2, 3].map { |i| next if i == 2; [i] })
p whole([1, 2, 3].map { |i| break [:out] if i == 2; [i] })

def same(rows) = rows[0].equal?(rows[1])
shared = [1, 2]
p same([1, 2].map { |i| shared }), same([1, 2].map { |i| [1, 2] })

class V
  attr_accessor :x
  def initialize(x) = @x = x
end
def xs(vs) = vs.map { |v| v.x }
p xs([1, 2].map { |i| V.new(i) })
def more(vs)
  vs << nil
  vs.size
end
p more([1, 2].map { |i| V.new(i) })

def guarded(rows)
  rows[0] << 0.5 if rows.size > 5
  rows
end
p guarded([1, 2].map { |i| ("a" * i).bytes })
