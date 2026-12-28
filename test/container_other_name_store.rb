# An Array stored in a Hash or an Array under one of its names takes another kind
# of element when it is read under another name.

def case_0
  a = [1]
  h = {}
  h2 = h
  h2[:x] = a
  h[:x] << "s"
  p a, h, h2
end
case_0

def case_1
  a = [1]
  h = {}
  h2 = h
  h[:x] = a
  h2[:x] << "s"
  p a
end
case_1

def case_2
  a = [1]
  r = []
  r2 = r
  r2 << a
  r[0] << "s"
  p a, r
end
case_2

def case_3
  a = [1]
  h = h2 = {}
  h2[:x] = a
  h[:x] << "s"
  p a
  b = [2]
  k = {}
  k2 = k
  k3 = k2
  k3[:y] = b
  k[:y] << :z
  p b
end
case_3

def case_4
  t = {}
  u = t
  t = {}
  c = [3]
  u[:x] = c
  t[:x] = [4]
  u[:x] << "s"
  p c, t
  v = [5]
  w = (t if u.size == 1)
  w[:z] = v
  t[:z] << :q
  p v
end
case_4

def case_5
  a = [1]
  h = {}
  g = h || {}
  g[:x] = a
  h[:x] << "s"
  p a
  b = [2]
  k = {}
  m = k.size == 0 ? k : {}
  m[:x] = b
  k[:x] << "s"
  p b
end
case_5

class T
  def initialize = @h = {}
  def put(a)
    h = @h
    h[:x] = a
  end
  def add(v) = @h[:x] << v
end
a = [1]
t = T.new
t.put(a)
t.add("s")
p a

class Opts
  def initialize(h = nil)
    @h = h || {}
  end
  def set(k, a)
    unless @h.frozen?
      t = (@h if a) || {}
      t[k] = a
    end
  end
  def add(k, v) = @h[k] << v
end
a = [1]
o = Opts.new
o.set(:x, a)
o.add(:x, :y)
p a
b = [1, 2]
q = {}
w = if b.empty?
  {}
else
  q
end
w[:x] = b
q[:x] << "s"
q[:n] = [7]
p b, w

class Store
  def initialize
    @h = {}
    @list = []
  end
  def put(k, a)
    h = @h
    store(h, k, a)
    l = @list
    l << a
  end
  def store(t, k, a)
    u = t
    u[k] = a
  end
  def add(k, v)
    t = @h
    r = t[k]
    r << v
  end
  def last(v) = @list[-1] << v
  def h = @h
end
a = [1]
t = Store.new
t.put(:x, a)
t.add(:x, "s")
t.last(:q)
p a, t.h
5.times { |i| t.put(i, [i]) }
t.add(3, nil)
p t.h[3], t.h[4]

class Box
  attr_reader :rows, :list
  def initialize
    @rows = {}
    @list = []
  end
  def add(k, a)
    @rows[k] = a
    @list << a
  end
end
a = [1]
r = Box.new
r.add(:x, a)
r.rows[:x] << "s"
r.list[0] << :t
p a, r.list

class Shelf
  attr_accessor :rows
  def initialize = @rows = {}
  def add(k, a) = @rows[k] = a
  def self.build(a)
    b = new
    b.add(:x, a)
    b
  end
end
a = [1]
rs = Shelf.build(a).rows
rs[:x] << "s"
p a
class Top < Shelf
  def top(v)
    t = rows
    t[:y] << v
  end
end
b = [2.5]
s = Top.new
s.add(:y, b)
s.top(nil)
p b, s.rows
