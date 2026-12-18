class Box
  attr_reader :tbl

  def initialize(tbl)
    @tbl = tbl
  end
end

class Sub < Box
end

class Store
  def floats(w) = w.tbl[:rows].last[:arr][0] = 1.5
  def syms(w) = w.tbl[:arr][0] = :sym
  def pushes(w) = w.tbl[:rows].first[:arr] << "s"
end

def rows = { rows: [{ n: 1, arr: [10] }, { n: 2, arr: [20] }] }

w = Box.new(rows)
Store.new.floats(w)
p w.tbl

w = Sub.new(rows)
Store.new.pushes(w)
p w.tbl

w = Box.new({ arr: [10] })
Store.new.syms(w)
p w.tbl

w = Box.new({ arr: [10] })
w.tbl[:arr][0] = 2.5
p w.tbl

t = [{ arr: [10] }, { arr: [20] }]
t.each { |r| r[:arr][0] = "s" }
p t
t = { arr: [10] }
p t

class Ba
  attr_reader :tbl
  def initialize(t) = (@tbl = t)
end

class Bb
  attr_reader :tbl
  def initialize(t) = (@tbl = t)
end

def widen_later(w) = w.tbl[:arr][0] = :sym

x = Ba.new({ arr: [1] })
widen_later(x)
p x.tbl
y = Bb.new({ arr: [2] })
widen_later(y)
p y.tbl
