# A container that an assignment answers, `(self.rows ||= []) << r`, `def keep(l) = self.rows = l`, `(@rows ||= []) << r`,
# is the one the variable holds: what is stored through it is found from the variable's reads.

class K1
  attr_accessor :rows
  def keep(l) = (self.rows = l)
end
def case1
  k = K1.new
  c = [1]
  k.keep([]) << c
  k.rows[0] << "s"
  p c, k.rows
end
case1

class K2
  attr_reader :rows
  def keep(l) = (@rows = l)
end
def case2
  k = K2.new
  c = [1]
  k.keep([]) << c
  k.rows[0] << "s"
  p c, k.rows
end
case2

class K3
  attr_reader :rows
  def rows=(l)
    @rows = l
  end
  def add(r)
    list = (self.rows ||= [])
    list << r
    r
  end
end
def case3
  k = K3.new
  c = [1]
  k.add(c)
  k.rows[0] << "s"
  p c, k.rows
  k.rows.push(:u)
  p k.rows
end
case3

class K4
  attr_accessor :rows
  def add(r) = (self.rows ||= []) << r
end
def case4
  k = K4.new
  c = [1]
  k.add(c)
  k.rows[0] << "s"
  p c, k.rows
end
case4

class K5
  attr_accessor :rows
  def init = self.rows = []
end
def case5
  k = K5.new
  k.init << [1]
  k.rows.first << "s"
  k.rows.push(:u)
  p k.rows
end
case5

class K6
  attr_accessor :rows
  def init = self.rows = {}
end
def case6
  k = K6.new
  c = [1]
  k.init[:a] = c
  k.rows[:a] << "s"
  k.rows["b"] = 2
  p c, k.rows
end
case6

class K7
  attr_accessor :rows
  def all = rows
  def pick(l) = l ? (self.rows = l) : rows
  def memo = self.rows ||= []
  def last_row
    list = (self.rows ||= [])
    list[0]
  end
end
def case7
  k = K7.new
  a = [1]
  k.memo << a
  k.last_row << "s"
  b = [2]
  k.all << b
  k.rows[1] << :z
  c = [3]
  k.pick(nil) << c
  k.rows[2] << nil
  p a, b, c, k.rows
  d = [4]
  k.pick([]) << d
  k.rows[0] << 2.5
  p d, k.rows
end
case7

class Base8
  attr_accessor :rows
end
class K8 < Base8
  def add(r) = (self.rows ||= []) << r
  def put(n, r) = (self.rows ||= {})[n] = r
end
class J8 < K8
end
def case8
  k = K8.new
  a = [1]
  k.add(a)
  k.rows[0] << "s"
  j = J8.new
  b = [2]
  j.put(:x, b)
  j.rows[:x] << "t"
  p a, b, k.rows, j.rows
end
case8

class K9
  def add(r) = (@rows ||= []) << r
  def add2(r) = (@rows || (@rows = [])) << r
  def row(i) = @rows[i]
end
def case9
  k = K9.new
  a = [1]
  k.add(a)
  k.row(0) << "s"
  b = [2]
  k.add2(b)
  k.row(1) << "t"
  p a, b
  h = nil
  c = [1]
  (h || (h = [])) << c
  h[0] << "s"
  (h ? h : [])[1] = d = [5]
  h[1] << :y
  p c, d, h
end
case9

S10 = Struct.new(:rows) do
  def add(r) = (self.rows ||= []) << r
  def keep(l) = self.rows = l
end
def case10
  s = S10.new
  a = [1]
  s.add(a)
  s.rows[0] << "s"
  b = [2]
  s.keep([]) << b
  s.rows[0] << "t"
  p a, b, s.rows
  t = S10.new
  (t.rows ||= []) << [7]
  t.rows[0] << :q
  p t.rows
end
case10

class K11
  attr_accessor :rows, :n
  def bump(d) = self.n = d
  def keep(l) = (self.rows = l)
end
def case11
  k = K11.new
  k.bump(3)
  p k.bump(4) + 1
  k.keep([1, 2]) << 3
  p k.rows.sum, k.rows
  k.keep(["a"]).each { |s| puts s }
  p k.rows
end
case11

def case12
  h = nil
  c = [1]
  (h || (h = [])) << c
  h[0] << "s"
  p c, h
end
case12

def case13
  h = [[0]]
  d = [5]
  (h ? h : [])[1] = d
  h[1] << :y
  p d, h
end
case13

class K14
  def add2(r) = (@rows || (@rows = [])) << r
  def row(i) = @rows[i]
end
def case14
  k = K14.new
  b = [2]
  k.add2(b)
  k.row(0) << "t"
  p b
end
case14

class K15
  def add(r) = (@rows ||= []) << r
  def row(i) = @rows[i]
end
def case15
  k = K15.new
  b = [2]
  k.add(b)
  k.row(0) << "t"
  p b
end
case15

class K16
  @@all = nil
  LOG = []
  def self.add(r) = (@@all ||= []) << r
  def self.at(i) = @@all[i]
  def self.reg(n, r) = (@reg ||= {})[n] = r
  def self.find(n) = @reg[n]
end
def case16
  a = [1]
  K16.add(a)
  K16.at(0) << "s"
  b = [2]
  K16.reg(:x, b)
  K16.find(:x) << 2.5
  p a, b
end
case16

class K17
  def add(k, r) = ((@rows ||= {})[k] ||= []) << r
  def rows(k) = @rows[k]
  def reset(r) = (@rows = {})[:a] = [r]
end
def case17
  k = K17.new
  a = [1]
  k.add(:a, a)
  k.rows(:a)[0] << "s"
  b = [2]
  k.reset(b)
  k.rows(:a)[0] << "t"
  p a, b
end
case17

class K18
  def add(r)
    (@rows ||= []).push(r)
    self
  end
  def each_row = @rows.each { |r| yield r }
end
def case18
  k = K18.new
  a = [1]
  k.add(a).add([2])
  k.each_row { |r| r << "s" }
  p a
end
case18

def case19
  x = nil
  (x ||= [1, 2]) << 3
  p x.sum
  (x &&= [4]) << 5
  p x
  y = [1]
  z = (y ||= []) << 2
  p z, y
end
case19

def case20
  $g20 = nil
  d = [1]
  ($g20 ||= {})[:a] = d
  $g20[:a] << "s"
  p d
end
case20

def case21
  $g21 = nil
  d = [1]
  ($g21 ||= []) << d
  $g21[0] << "s"
  p d
end
case21

class K22
  def self.reg(n, r) = (@reg ||= {})[n] = r
  def self.find(n) = @reg[n]
end
def case22
  b = [2]
  K22.reg(:x, b)
  K22.find(:x) << 2.5
  p b
end
case22
