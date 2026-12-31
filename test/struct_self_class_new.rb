# self.class.new in a Struct's or Data's method gives the members the types of its arguments.
Pair = Struct.new(:a, :b) do
  def +(o) = self.class.new(a + o.a, b + o.b)
  def with_a(v) = self.class.new(v, b)
  def first_only = self.class.new(a)
end
r = [Pair.new(1, 2), Pair.new(3, 4)].sum(Pair.new(0, 0))
p r, r.b, r.with_a("x"), r.with_a([1, nil].last).a, r.first_only, r.first_only.b

local = Struct.new(:a, :b) { def +(o) = self.class.new(a + o.a, b + o.b) }
p [local.new(1, 2), local.new(3, 4)].sum(local.new(0, 0)).b

Named = Struct.new(:name, :size) { def +(o) = self.class.new(name + o.name, size + o.size) }
n = [Named.new("a", 2), Named.new("b", 4)].sum(Named.new("", 0))
p n, n.name, n.size

class Sub < Struct.new(:a, :b)
  def set(v) = self.class.new(v, b)
end
p Sub.new(1, 2).set(:s), Sub.new(1, 2).set(2.5).a

Point = Data.define(:x, :size) do
  def +(o) = self.class.new(x: x + o.x, size: size + o.size)
  def at(v) = self.class.new(v, size)
end
q = [Point.new(1, 2), Point.new(3, 4)].sum(Point.new(0, 0))
p q, q.size, q.at("y"), q.at(nil).x

Key = Struct.new(:k, :v, keyword_init: true) { def put(x) = self.class.new(k: x) }
p Key.new(k: 1, v: 2).put("z"), Key.new(k: 1, v: 2).put("z").v

# a class another inherits from
Base = Struct.new(:a) { def set(v) = self.class.new(v) }
class Kid < Base; end
p Base.new(1).set("b"), Kid.new(1).set(nil), Kid.new(2).set([3])

# the counts CRuby checks, and members left out
Three = Struct.new(:a, :b) do
  def big = self.class.new(1, 2, 3)
  def none = self.class.new
end
begin
  Three.new(1, 2).big
rescue ArgumentError => e
  puts e.message
end
p Three.new(1, 2).none
