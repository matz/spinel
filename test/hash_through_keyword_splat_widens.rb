# A Hash that reaches a keyword through a `**` takes any key stored there, and its maker sees it.
class Base
  attr_reader :m
  def initialize(m: {}) = @m = m
  def self.build(**o) = new(**o)
  def self.make(**) = new(**)
  def with(**o) = self.class.new(m: @m, **o)
end
class Part < Base
  def initialize(z, **o)
    super(**o)
    @z = z
  end
end
b = Base.build(m: { k: 1 })
b.m["a"] = 2
p b.m, Base.build.m
h = { q: 1 }
k = Base.make(m: h)
k.m["a"] = 2
p k.m, h
w = Base.new.with(m: { k: 1 })
w.m["a"] = 2
p w.m
x = Part.new(1, m: { k: 1 })
x.m["a"] = 2
p x.m, Part.new(2).m

def put(m: {}, n: 1)
  m["s"] = n
  m
end
def once(**o) = put(**o)
def twice(**o) = once(**o, n: 2)
def forward(...) = put(...)
p twice(m: { k: 1 }), forward(m: { j: 1 }), put
OPTS = { m: { k: 1 } }.freeze
p put(**OPTS), OPTS
l = { m: { z: 1 } }
p put(**l, n: 3), l

# into the rest's own element
def own(**o)
  o[:m]["s"] = 1
  o
end
def own_twice(**o) = own(**o)
p own_twice(m: { k: 1 }, other: { a: 1 })
l = { m: { z: 1 } }
p own(**l), l

# keys of one kind alone
def same(m: {}) = m.merge!(b: 2)
def same_twice(**o) = same(**o)
p same_twice(m: { a: 1 })
