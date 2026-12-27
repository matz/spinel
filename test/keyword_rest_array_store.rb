# An Array handed to a method's **opts, or through a **hash to a keyword,
# takes a store of another kind.
def by_key(**opts)
  opts[:x] << "s"
  opts.fetch(:y) << nil
end
a = [1]
b = [2.5]
by_key(x: a, y: b)
p a, b
def each_pair(**opts)
  opts.each { |k, v| v << k }
end
c = [1]
d = ["x"]
each_pair(c: c, d: d)
p c, d
e = [1]
h = {x: e, y: [2]}
by_key(**h)
p e, h
def inner(**opts) = opts[:x] << "inner"
def outer(**opts) = inner(**opts)
f = [1]
outer(x: f)
p f
def named(n:, **opts)
  opts[:list] << n
end
g = [1]
i = [1]
named(n: "s", list: g)
named(n: 2, list: i)
p g, i
def keywords(a:, b: nil)
  a << "kw"
  b << 1.5 if b
end
j = [1]
k = [2]
both = {a: j, b: k}
keywords(**both)
p j, k
class Holder
  def initialize(**opts) = @list = opts[:list]
  def add(x) = @list << x
end
l = [1]
Holder.new(list: l).add("held")
p l
# a store of the Array's own kind
def same(**opts) = opts[:x] << 3
m = [1, 2]
same(x: m)
p m, m.sum
# through an anonymous **
def relay(**) = inner(**)
def relay_more(**) = relay(y: 1, **)
def relay_keyword(**) = keywords(**)
q = [1]
relay(x: q)
p q
r = [1]
relay_more(x: r)
p r
s = [1]
relay_keyword(a: s)
p s
# through a **hash in a Hash
t = [1]
inside = {x: t}
inner(**{**inside})
p t
u = [1]
from = {x: u}
joined = {**from, y: 2}
joined[:x] << "joined"
p u, joined
