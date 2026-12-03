# Proc#[] on a Proc held in a value of more than one kind: a braced Hash
# is a positional argument, which a lambda taking only keywords refuses,
# and `[k: v]` or `[**h]` passes keywords, as the call does.

f = ->(**x) { x }
g = [f, 1][0]
p((g[{a: 1}] rescue $!))
p((g[a: 1] rescue $!))
p((g.call({a: 1}) rescue $!))
p((g.call(a: 1) rescue $!))
p((g.({a: 1}) rescue $!))
h = {a: 2}
p((g[h] rescue $!))
p((g[**h] rescue $!))

k = ->(y, **x) { [y, x] }
m = [k, 1][0]
p((m[{a: 1}] rescue $!))
p((m[1, a: 1] rescue $!))

pr = proc { |**x| x }
q = [pr, 1][0]
p((q[{a: 1}] rescue $!))
p((q[a: 1] rescue $!))

one = ->(y) { y }
o = [one, 1][0]
p o[{a: 1}]
p o[a: 3]
p o[5]

t = [{ {a: 1} => 5 }, 1][0]
p t[{a: 1}]
p t[a: 1]
