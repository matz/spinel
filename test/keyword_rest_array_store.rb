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
