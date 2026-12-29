class Bag
  def walk
    yield 1
    :walked
  end
  def put = 1
end
def w(v)
  r = []
  x = v.walk { |e| r << e }
  [r, x]
end
def m(v) = v.put
q = Bag.new
p w(q), w(Bag.new), m(q), q.put
class Bag
  def walk
    yield 2
    :walked2
  end
  def put = 2
end
p w(q), w(Bag.new), m(q), q.put
def q.first = 1
p w(q), m(q), q.put
class Par
  def a = :par
  def hid = :h
  def two(x, y = 2) = [x, y]
end
class Kid < Par
  def show = [a, two(1)]
end
def sh(v) = [v.show, v.a, v.two(3)]
k = Kid.new
p k.show, sh(k), k.respond_to?(:hid)
class Kid
  def a = :kid
  private def hid = :kid_h
  def two(x, y = 5) = [y, x]
end
p k.show, sh(k), k.respond_to?(:hid)
class << k
  def zork = [a, hid]
end
p k.zork, sh(k), sh(Kid.new)
