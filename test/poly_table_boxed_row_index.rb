# `@t[i][j]` over a table of boxed rows read each element as an Integer
# when a row was stored from a method's boxed answer, a conditional or a
# local holding one (a row of another boxed table too): a String element
# came back as 0.

class ByCall
  def initialize = @banks = [[]]
  def bank(f) = @banks[0] = pattern(f)
  def first = @banks[0][0]
  def pattern(f) = f ? [1] : ["x", 2]
end
s = ByCall.new
p s.bank(false)
p s.first

class ByTernary
  def initialize = @rows = [[]]
  def put(f) = @rows[0] = (f ? [1] : ["y", 2])
  def first = @rows[0][0]
end
t = ByTernary.new
p t.put(false)
p t.first

class ByLocal
  def initialize = @cells = [[]]
  def put(f)
    r = make(f)
    @cells[0] = r
  end
  def first = @cells[0][0]
  def make(f) = f ? [1] : ["z", 2]
end
u = ByLocal.new
p u.put(false)
p u.first

# a local written as a row of Integers that grows a String later
class ByGrown
  def initialize = @cells = [nil] * 2
  def put(i)
    x = [1]
    x << "g"
    @cells[i] = x
  end
  def put_row(i) = @cells[i] = [5, 6, 7]
  def at(i, j) = @cells[i][j]
end
g = ByGrown.new
g.put_row(0)
g.put(1)
p g.at(0, 2)
p g.at(1, 1)

class ByOtherTable
  def initialize
    @banks = [[]]
    @patterns = [[]]
  end
  def bank = (@banks[0] = pattern; nil)
  def first = @banks[0][0]
  def pattern
    row = @patterns[0]
    row << "w"
    row << 2
    row
  end
end
v = ByOtherTable.new
v.bank
p v.first

# a table of bound methods and Integer Arrays still reads an Integer
class Mem
  def initialize
    @fetch = [nil] * 4
    @ram = [7, 8, 9, 10]
  end
  def peek_io(a) = a * 100
  def map(a, peek) = @fetch[a] = peek
  def fetch(a) = @fetch[a][a]
end
m = Mem.new
m.map(0, m.method(:peek_io))
m.map(1, [5, 6, 7, 8])
p m.fetch(0) + m.fetch(1)

# so does one whose entry a conditional picks among those
class Picked
  def initialize
    @fetch = [nil] * 4
    @ram = [7, 8, 9, 10]
  end
  def peek_io(a) = a * 100
  def map(a, kind) = @fetch[a] = kind == 0 ? method(:peek_io) : @ram
  def fetch(a) = @fetch[a][a]
end
q = Picked.new
q.map(1, 0)
q.map(2, 1)
p q.fetch(1) + q.fetch(2)

# and one stored through a local that keeps its old entry or takes a new
# one, by a chained write
class Kept
  def initialize
    @fetch = [nil] * 4
    @ram = [7, 8, 9, 10]
  end
  def peek_io(a) = a * 100
  def map(a, k)
    e = @ram
    e = k == 0 ? method(:peek_io) : e
    @fetch[a] = @last = e
  end
  def fetch(a) = @fetch[a][a]
end
w = Kept.new
w.map(1, 0)
w.map(2, 1)
p w.fetch(1) + w.fetch(2)
