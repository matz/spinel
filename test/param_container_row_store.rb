# An Array held by a Hash or an Array that a method gets as a parameter, then
# given another kind of value: the method stores it, or reads it, or both.
def store_in(h, a) = h[:x] = a
def add_to(h, v) = h[:x] << v

a = [1]
h = {}
h[:x] = a
add_to(h, "s")
p a

def fill(h, a) = h[:x] = a
b = [1]
h = {}
fill(h, b)
h[:x] << "s"
p b

# through a second method each way
def fill2(h, a) = store_in(h, a)
def use2(h, v) = add_to(h, v)
c = [1]
h = {}
fill2(h, c)
use2(h, 2.5)
p c

# the Hash of an instance variable
class Reg
  def initialize = @h = {}
  def set(a) = put(@h, a)
  def put(h, a) = h[:x] = a
  def add(v) = @h[:x] << v
end
d = [1]
r = Reg.new
r.set(d)
r.add("s")
p d

# rows of an Array
def keep(rows, a) = rows << a
e = [1]
rows = []
keep(rows, e)
rows[0] << "s"
p e

# keywords, for the store and for the read
def fill_kw(into:, a:) = into[:x] = a
f = [1]
h = {}
fill_kw(into: h, a: f)
h[:x] << 2.5
p f

def use_kw(h:) = h[:x] << "s"
g = [1]
h = {}
h[:x] = g
use_kw(h: h)
p g

# merge!, and a parameter with a default
def merge_in(h, a) = h.merge!(x: a)
i = [1]
h = {}
merge_in(h, i)
h[:x] << "s"
p i

def fill_opt(a, h = {})
  h[:x] = a
  h
end
j = [1]
h = {}
fill_opt(j, h)
h[:x] << "s"
p j

# a method that hands its parameter to itself
def walk(h, a, n)
  h[n] = a
  walk(h, a, n - 1) if n > 0
end
k = [1]
h = {}
walk(h, k, 2)
h[0] << "s"
p k, h.size

# in parentheses
l = [1]
h = {}
fill((h), l)
h[:x] << "s"
p l

m = [1]
h = {}
fill_kw(into: ((h)), a: m)
h[:x] << "s"
p m

# rows of one kind that a method stores in an empty Array: a table, whose type settles
table = []
keep(table, [1, 2])
keep(table, [3])
table[0] << 7
p table, table[0].sum
kept = [1.5]
mixed = []
keep(mixed, kept)
row = mixed[0]
row << "s"
p kept
