# A row of a table a parameter or an instance variable holds takes a value of another kind, by a push or by an index
# store, and the Arrays handed to the table from outside are made to hold it.
def keep(rows, a) = rows << a

def keep_and_push(rows, a)
  rows << a
  rows[0] << "s"
end

def push_first(rows) = rows[0] << "u"

def put(rows, a)
  rows << a
  rows[0][0] = "t"
end

a = [1]
t = []
keep_and_push(t, a)
p a, t

b = [2]
t2 = []
keep(t2, b)
push_first(t2)
p b

c = [3]
t3 = []
put(t3, c)
p c, t3

# An index store into a row of a local's table.
d = [4]
t4 = []
keep(t4, d)
t4[0][1] = "s"
p d

e = [5]
t5 = []
keep(t5, e)
t5[0][0] = t5[0][0] + 0.5
p e

f = [1.5]
t6 = []
keep(t6, f)
t6[0][0] = 2
p f

class Table
  def initialize = (@rows = []; @nums = [])
  def keep(r) = @rows << r
  def keep_num(r) = @nums << r
  def add(x) = @rows[0] << x
  def set(x) = @rows[0][0] = x
  def add_local(x)
    r = @rows[0]
    r << x
  end
  def sum = @nums[0].sum
end

g = [6]
n = [7, 8]
k = Table.new
k.keep(g)
k.keep_num(n)
k.add("v")
k.set("w")
k.add_local("x")
p g, n, k.sum
