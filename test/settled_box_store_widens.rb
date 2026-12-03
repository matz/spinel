# A store, push or op-assign of a value still boxed once the types settle,
# of a kind the typed Array does not hold, makes it the general Array, as
# CRuby stores it: into a local's, an ivar's (also through a local that
# aliases it), a parameter's and a returned Array.
H = { a: Rational(1, 3), b: 2.5, c: "str", d: :sym }

def pick(k) = H[k]

r = [1, 2]
r[0] = pick(:a)
p r

f = [1.0, 2.0]
f << pick(:c)
p f

g = [1.0, 2.0]
g[1] += pick(:a)
p g

class Bag
  def initialize = (@xs = Array.new(2, 0.0))
  def put(v) = (@xs[1] = v; @xs)
  def add(v) = (@xs << v; @xs)
end
b = Bag.new
p b.put(pick(:d))
p b.add(pick(:a))

class Row
  def initialize = (@fs = [0.5, 1.5]; @is = [1, 2])
  def via_store(v) = (t = @fs; t[0] = v; @fs)
  def via_push(v) = (u = @is; u << v; @is)
end
w = Row.new
p w.via_store(pick(:c))
p w.via_push(pick(:d))

def push_into(arr, v) = (arr << v; arr)
p push_into([0.5], pick(:c))
p push_into([1, 2], pick(:a))

def fresh(v)
  a = Array.new(2, 0)
  a[0] = v
  a
end
p fresh(pick(:b))
