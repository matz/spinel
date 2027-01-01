# A Struct's or Data's initialize that the class does not define, called by the program itself: a record built by
# allocate and send(:initialize), as a loader does, and one initialized again, which a frozen record refuses.
def t
  yield
rescue ArgumentError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end
M = Data.define(:amount, :unit)
a = M.new(1, "km")
t { a.send(:initialize, amount: 2, unit: "m"); nil }
p a
P = Struct.new(:x, :y) do
  def reset = (initialize; self)
end
b = P.new(1, 2)
p b.reset, b.reset.equal?(b)
b.freeze
t { b.send(:initialize, 5); nil }
class Loader
  def load(cls, h)
    o = cls.allocate
    o.send(:initialize, **h)
    o
  end
end
User = Data.define(:name, :age) do
  def label = "#{name} (#{age})"
end
class Pair < Data.define(:l, :r)
  def sum = l + r
end
p Loader.new.load(User, { name: "a", age: 3 }).label
p Loader.new.load(Pair, { l: 1, r: 2 }).sum
t { Loader.new.load(User, { name: "a" }) }
t { Loader.new.load(User, { name: "a", age: 1, z: 2 }) }
Empty = Data.define
p Empty.new

c = M.allocate
c.send(:initialize, amount: 1, unit: "km")
p c, c.frozen?, c == M.new(1, "km"), c.eql?(a), c.hash == a.hash
d = M.allocate
d.send(:initialize, amount: 1, unit: d)
p d
K = Struct.new(:x, keyword_init: true)
k = K.allocate
k.send(:initialize, x: 4)
p k, K.new(x: 1)
t { K.new(x: 1, z: 3) }
q = P.allocate
q.send(:initialize, 1)
p q
q.send(:initialize, "s", 2.5)
p q, P.new(1), P.new(x: 1, y: "s"), P.new({ x: 1 }, 2)
t { P.new(1, 2, 3) }
t { M.new(1) }
t { M.new(1, 2, 3) }
t { M.new(amount: 1, z: 2, unit: 3) }
t { M.allocate.send(:initialize, amount: 1); nil }
module Shown
  def shown = "<#{x}>"
end
R = Struct.new(:x) do
  include Shown
end
r = R.allocate
r.send(:initialize, 4)
p r.shown
