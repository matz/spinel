# An object's own method, over a method of its class that the program defines again: until the object's def has run, and
# in a dup, the class's method in force answers.
class Bag
  attr_reader :log
  def first = 3
  def put(a, &b) = [:put, a, b ? b.call(a) : nil]
  def walk
    yield 1
    :walked
  end
end
class Kid < Bag; end
def m(v) = v.first
def w(v)
  r = []
  x = v.walk { |e| r << e }
  [r, x]
end
o = Bag.new
k = Kid.new
q = Bag.new
p o.first, m(o), m(k), o.put(1), o.put(2) { |x| x * 5 }, w(o), w(q)
class Bag
  def first = :bag
  def put(a, &b) = [:put2, a, b ? b.call(a) : nil]
  def walk
    yield 2
    yield 3
    :walked2
  end
end
p o.first, m(o), m(k), o.put(1), o.put(2) { |x| x * 5 }, w(o), w(q)
def o.first = 9
class << k
  def first = [super, :own]
  def other = 1
end
def o.put(a, &b) = [:mine, a]
def o.walk
  yield 9
  :own
end
q.define_singleton_method(:first) { "q" }
p o.first, m(o), m(k), k.first, m(q), o.put(1), w(o), w(q)
p m(o.dup), m(k.dup), m(q.dup), o.dup.put(4), w(o.dup), m(o.clone)
class Kid
  def first = :kid
end
p m(o), m(k), m(k.dup), m(Kid.new)
class Bag
  def first = "again"
end
p m(o), m(k), m(o.dup), m(Bag.new), m(Kid.new)
p o.singleton_methods.sort, k.singleton_methods.sort, Bag.instance_methods(false).sort
