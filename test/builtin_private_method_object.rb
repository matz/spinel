# A builtin's private method (initialize, initialize_copy, initialize_dup,
# initialize_clone, respond_to_missing?) is found by method and
# instance_method, with the owner, arity, parameters and #inspect CRuby gives
# it.

m = [].method(:initialize)
p m
p m.owner
p m.arity
p m.parameters
p [].respond_to?(:initialize)
p [].respond_to?(:initialize, true)

h = {}.method(:initialize)
p h, h.arity, h.parameters
s = "".method(:initialize_copy)
p s, s.owner, s.arity
p "".method(:initialize_dup).parameters
i = 1.method(:initialize)
p i, i.owner, i.arity
p :a.method(:initialize_clone)
f = 1.5.method(:respond_to_missing?)
p f, f.owner, f.arity
r = (1..2).method(:initialize)
p r, r.parameters
t = Time.at(0).method(:initialize)
p t, t.owner, t.arity

e = Exception.new.method(:initialize)
p e, e.arity, e.owner, e.parameters
k = KeyError.new("x").method(:respond_to_missing?)
p k, k.owner
n = NoMethodError.new.method(:initialize)
p n, n.owner
x = //.method(:initialize)
p x, x.arity, x.owner

class Foo; end
g = Foo.new.method(:initialize_copy)
p g, g.owner, g.arity, g.parameters
j = Foo.new.method(:initialize)
p j, j.owner, j.arity

u = Array.instance_method(:initialize)
p u, u.owner, u.arity, u.parameters
v = Hash.instance_method(:initialize_copy)
p v, v.owner, v.arity
w = String.instance_method(:respond_to_missing?)
p w, w.owner, w.arity
z = Hash.instance_method(:initialize)
p z, z.parameters
p Integer.instance_method(:initialize)

xs = [[1], "a", Object.new, 1.5, {a: 1}, :s, 3, 1..2, Time.at(0), Foo.new]
xs.each do |y|
  q = y.method(:initialize)
  p [q.owner, q.arity, q.parameters, q.inspect]
  q2 = y.method(:initialize_copy)
  p [q2.owner, q2.arity, q2.inspect]
end
