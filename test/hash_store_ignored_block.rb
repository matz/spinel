# Hash#store leaves a block it is given unused, in a value position too:
# a literal block, `&:sym`, a Proc or nil local, a method's own block
# handed on, and a send of a name the run decides that carries one.
h = { x: 1 }
p(h.store(:y, 5) { })
p(h.store(:z, 6, &:foo))
b = nil
p(h.store(:w, 7, &b))
pr = proc { 0 }
p(h.store(:v, 8, &pr))
p h

def f(h, &blk) = h.store(:k, 2, &blk)
g = {}
p f(g)
p(f(g) { })
p g

m = [:store, :x][0]
args = [:q, 3]
s = {}
s.__send__(m, *args, &b)
s.__send__(m, :r, 4, &pr)
s.__send__(m, :t, 5) { }
p s

bad = 5
begin
  h.store(:u, 1, &bad)
rescue TypeError => e
  p e.message
end
p h.key?(:u)
