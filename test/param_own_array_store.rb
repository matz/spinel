# An Array a method writes to its own parameter, or gives it as a default,
# takes a value of another kind stored through the parameter.
def direct(r = nil)
  r = [1]
  r << "s"
  p r
end
direct
def default(r = [1])
  r << "s"
  p r
end
default
a = [2.5]
default(a)
p a
def default_kw(r: [1])
  r << "s"
  p r
end
default_kw
def renamed(r)
  r = [1.5]
  q = r
  q.unshift("s")
  q.concat([nil])
  p r, q
end
renamed(nil)
renamed([2])
def when_nil(r)
  r = [1, 2] if r.nil?
  q = r
  q << :s
  p r, q
end
when_nil(nil)
b = [3]
when_nil(b)
p b
def multiple(r)
  r, x = [1], 2
  q = r
  q[0] = "s"
  p r, x
end
multiple(nil)
def from_hash(r = nil)
  h = { a: [1] }
  r = h[:a]
  r << "s"
  p h
end
from_hash
class Holder
  attr_reader :list
  def initialize = @list = [1, 2]
  def add(r = nil)
    r = @list
    q = r
    q << "s"
  end
end
o = Holder.new
o.add
p o.list
def row(r = nil)
  rows = [[1.5], [2.5]]
  r = rows[1]
  q = r || []
  q << "s"
  p rows
end
row
def push_to(x) = x << "s"
def handed_on(r = nil)
  r = [1, 2]
  push_to(r)
  p r
end
handed_on
# stores of the Array's own kind
def same(r = nil)
  r = [1, 2]
  r << 3
  p r, r.sum
end
same
