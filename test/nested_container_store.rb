# An Array stored in a container that is itself kept in a Hash or an Array takes
# another kind of element when it is read back through both.

def fill(rows, a) = rows[0][:w] = a
def use(rows, v) = rows[0][:w] << v

def rows_pushed
  a = [1]
  rows = []
  rows << { x: a }
  rows[0][:x] << "s"
  p a
end
rows_pushed

def rows_splatted
  a = [1]
  rows = []
  hashes = [{ x: a }]
  rows.push(*hashes)
  rows[0][:x] << "s"
  p a
end
rows_splatted

def ways
  rows = [{}]
  a = [1]
  rows[0][:x] = a
  rows[0][:x] << "s"
  p a
  b = [2]
  row = rows[0]
  row[:y] = b
  rows.first[:y] << :t
  p b, rows
  c = [3]
  h = {}
  (h[:k] ||= {})[:z] = c
  h[:k][:z] << nil
  p c, h
  d = [4]
  t = {}
  t[:a] ||= {}
  t[:a][:b] ||= []
  t[:a][:b] << d
  t[:a][:b][0] << "u"
  p d, t
  e = [5]
  fill(rows, e)
  rows[0][:w] << 1.5
  p e
  use(rows, "z")
  p e
end
ways

def deep
  a = [1]
  h = { x: { y: { z: a } } }
  h[:x][:y][:z] << "s"
  h.dig(:x, :y, :z) << :t
  p a
  b = [2]
  g = {}
  g[:x] = {}
  g[:x][:y] = {}
  g[:x][:y][:z] = b
  g[:x][:y][:z] << "s"
  p b, g
end
deep

def dug
  a = [1]
  h = { x: { y: { z: a } } }
  h.dig(:x, :y, :z) << "s"
  p a
  b = [2]
  g = { x: [] }
  g[:x] << b
  g.dig(:x, 0) << nil
  p b
  c = [3]
  t = [[:k, c], [:l, [0]]].to_h
  t[:k] << :s
  p c, t
end
dug

class Conf
  def initialize = @c = {}
  def set(k, h) = @c[k] = h
  def add(k, n, v) = @c[k][n] << v
  def show = @c
end
c = Conf.new
l = [1]
c.set(:db, { ports: l })
c.add(:db, :ports, "x")
p l, c.show

class Reg
  attr_reader :all
  def initialize = @all = {}
  def put(a, b, v) = (@all[a] ||= {})[b] = v
  def add(a, b, v) = @all[a][b] << v
end
r = Reg.new
l = [1]
r.put(:p, :q, l)
r.add(:p, :q, "s")
p l, r.all
m = [2]
r.all[:p][:r] = m
r.all[:p][:r] << :x
p m
n = [3]
r.all[:p][:s] = n
r.add(:p, :s, nil)
p n
