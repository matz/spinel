# A map of a table a method's parameter holds binds each row to
# its block's parameter. The row takes its type while the types are still
# being worked out, and gives it back where the table turns out to hold
# something else.

def mul(a, b) = a.map { |r| b.map { |c| r.zip(c).sum { |x, y| x * y } } }
p mul([[1, 2], [3, 4]], [[1, 3], [2, 4]])

def fmul(a, b) = a.map { |r| b.map { |c| r.zip(c).sum { |x, y| x * y } } }
p fmul([[1.5, 2.0], [3.0, 4.5]], [[1.0, 3.0], [2.0, 4.0]])

# a second call hands in rows of another kind, or a row that is none
def sums(a) = a.map { |r| r.sum }
p sums([[1, 2], [3, 4]])
p sums([[1, 2], [3.5, 4]])
def sizes(a) = a.map { |r| r.nil? ? 0 : r.size }
p sizes([[1, 2], [3]])
p sizes([[1, 2], nil])
def firsts(a) = a.map { |r| r.first }
p firsts([[1, 2], []])
p firsts([["a", "b"], ["c"]])

# the block stores in the row something its type has no room for
def grow(a) = a.map { |r| r << 1.5; r }
p grow([[1, 2], [3]])
def holes(a)
  a.map { |r| r[0] = nil; r }
end
p holes([[1, 2], [3]])

# the row outlives the block, and is changed there
$kept = []
def keep(a) = a.map { |r| $kept << r; r.size }
p keep([[1, 2], [3]])
$kept[0] << "s"
p $kept
def rows(a) = a.map { |r| r }
b = rows([[1, 2], [3]])
b[0] << :q
p b

# the block writes its parameter, or an inner block takes the name
def named(a) = a.map { |r| r = r.to_s; r }
p named([[1, 2], [3]])
def inner(a) = a.map { |r| r.map { |r| r.to_s } }
p inner([[1, 2], [3]])
def pair(a) = a.map { |x, y| [y, x] }
p pair([[1, 2], [3]])

# the filters, which keep the table boxed
def large(a) = a.select { |r| r.sum > 3 }
p large([[1, 2], [3, 4]])
def small(a) = a.reject { |r| n = 0; h = proc { |x| n += x }; r.each(&h); n > 3 }
p small([[1, 2], [3, 4]])
def down(a) = a.sort_by { |r| -r[0] }
p down([[1, 2], [3, 4]])
def tidy(a)
  a.select! { |r| r.sum > 3 }
  a.reject! { |r| r.size > 2 }
  a.sort_by! { |r| -r[0] }
  a.delete_if { |r| r.empty? }
  a
end
p tidy([[1, 2], [3, 4], [5, 6], [7, 8, 9]])

# the table in an object, and the row handed to the caller's block
class Matrix
  attr_reader :rows
  def initialize(rows) = @rows = rows
  def cols = (0...rows[0].size).map { |j| rows.map { |r| r[j] } }
  def *(o) = Matrix.new(rows.map { |r| o.cols.map { |c| r.zip(c).sum { |x, y| x * y } } })
  def each_row = rows.map { |r| yield r }
end
p (Matrix.new([[1, 2], [3, 4]]) * Matrix.new([[5, 6], [7, 8]])).rows
p Matrix.new([[1, 2], [3, 4]]).each_row { |r| r.max }
p Matrix.new([[1.5, 2], [3, 4]]).each_row { |r| r.max }
