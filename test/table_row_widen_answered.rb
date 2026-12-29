# A row of a table that a method answers, a default argument builds, or an
# instance variable holds takes an element of another kind
def keep(rows, a)
  rows << a
  rows
end
def add(rows, a) = rows << a
def two(rows, a) = rows.push(a).push([7])
def make = [[1], [2]]

e = [1]
rows = keep([], e)
rows[0] << "s"
p e, rows

f = [1]
keep([], f)[0] << "direct"
p f

g = add(make, [3])
g[0] << "s"
g[2] << :z
p g

h = two([[1]], [2])
h[2][0] = "x"
p h

def use(rows = [[0]])
  rows[0] << "s"
  rows
end
p use, use([[1]])

def use_key(rows: [[0]])
  rows[0][0] = 2.5
  rows
end
p use_key, use_key(rows: [[1]])

class Table
  def initialize = @rows = [[1], [2]]
  def add(x) = @rows[0] << x
  def keep(a)
    @rows << a
    @rows
  end
end
t = Table.new
t.add("s")
t.add(3)
i = [4]
r = t.keep(i)
r[2] << "own"
p r, i
