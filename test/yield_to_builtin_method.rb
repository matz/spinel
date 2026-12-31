# A yielding method given a builtin value's Method as its block hands it
# what it yields, whatever the types.
def pairs
  yield :a, "s"
  yield "b", 2
end

def one = yield("zz")
def float = yield(2.5)
def splat(xs) = yield(*xs)

h = { "k" => 1 }
pairs(&h.method(:store))
p h

ints = { 1 => 1 }
m = ints.method(:store)
pairs(&m)
p ints

p one(&{ "zz" => 3 }.method(:[]))
p one(&"zz".method(:==))
p float(&5.method(:+))
p float(&[1, 2.5].method(:include?))

s = { 0 => 1 }
splat([:a, "v"], &s.method(:store))
p s

class Rows
  def each
    yield "t", 1.5
    yield :u, nil
  end
end
r = { 0 => 1 }
Rows.new.each(&r.method(:store))
p r

# the element of an Array literal around a block's parameter
w = { "k" => 1 }
[:q].each { |a| [a].each_with_index(&w.method(:store)) }
p w
