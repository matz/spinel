# An element read out of an instance variable's Array or Hash, used as an
# index, is first asked about while the types are still settling: whether it
# may be a Range changes from no to yes as a method's value turns out to be
# one, with nothing else in the program changed.
class Rows
  def initialize(v) = @rows = [v, 0]
  def pick(a)
    i = @rows[0]
    use(a, i)
  end
  def use(a, i) = a[i]
end
def a1(q) = a2(q)
def a2(q) = a3(q)
def a3(q) = q ? (0..1) : 2
x = a1(false)
p Rows.new(x).pick([1, 2, 3])
x = a1(true)
p Rows.new(x).pick([1, 2, 3])

# written and read in one method, the Range from two that call each other
class Cells
  def put(a, i)
    @cells = [i]
    j = @cells[0]
    a[j]
  end
  def relay(a, i) = put(a, i)
end
def wide(q) = q > 3 ? narrow(q) : 1
def narrow(q) = q > 4 ? wide(q - 5) : (1..2)
c = Cells.new
p c.relay([1, 2, 3], wide(1))
p c.relay([1, 2, 3], wide(4))

# through a parameter, a local and a second variable, in a Hash
class Table
  def fill(v)
    h = { at: v }
    @first = h
    @second = @first
  end
  def cut(s)
    k = @second[:at]
    part(s, k)
  end
  def part(s, k) = s[k]
end
def b1(q) = b2(q)
def b2(q) = b3(q)
def b3(q) = q ? (1..) : 0
t = Table.new
t.fill(b1(false))
p t.cut("abcd")
t.fill(b1(true))
p t.cut("abcd")
