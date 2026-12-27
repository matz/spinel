# A caller's Array passed as a keyword takes a value of another kind stored
# through the keyword's parameter.
def push(r: nil)
  r << "s"
  p r
end
a = [2.5]
push(r: a)
p a
push(r: [1])
push(r: ["x"])
def both(list:, v:)
  list << v
  p list
end
b = [1]
both(list: b, v: "s")
p b
c = ["x"]
both(list: c, v: 2)
p c
def inner(r: nil) = r << :z
def outer(r: nil) = inner(r: r)
d = [1]
outer(r: d)
p d
e = [1.5]
outer(r: e)
p e
class Holder
  def initialize(list: nil) = @list = list
  def add(x) = @list << x
end
f = [1]
Holder.new(list: f).add("s")
p f
g = [1.5]
Holder.new(list: g).add(:t)
p g
def index(r: nil)
  r[0] = "s"
  p r
end
index(r: [1, 2])
index(r: [1.5])
index(r: [3].map { |x| x + 1 })
def hash_store(h: nil)
  h[:a] = "s"
  p h
end
h = { a: 1 }
hash_store(h: h)
p h
hash_store(h: { "k" => 1 })
# stores of the Array's own kind
def same(r: nil)
  r << 2 if r
  p r
end
i = [1]
same(r: i)
p i.sum
same
