# A store of another kind into a typed Array through an expression that
# answers that Array (a tap, a then whose block answers its parameter, a
# conditional, a literal proc or lambda called with it) widens the Array, as
# a store through the variable does.
a = [1.5]
a.tap { } << :k
p a
b = [1.5]
(b.empty? ? [2.5] : b) << :k
p b
c = [1]
c.then { |e| e } << :k
p c
d = [1.5]
d.tap { }[1] = :k
p d
e = [1.5]
proc { |x| x }.call(e).push(:k, :j)
p e
f = [1.5]
f.tap { }.unshift(:k)
p f
g = [1.5]
g.tap { } << "s"
p g
h = [1.5]
h.tap { } << [1]
p h
i = ["s"]
i.tap { } << :k
p i
j = [1]
y = j.then { |z| z }
y << "s"
p j
k = [1.5]
k.then { _1 } << :k
k.then { it }.insert(0, :j)
p k
l = [1]
m = [2]
(ARGV.size > 9 ? l : m)[0] = "s"
p l, m
n = [1]
n.yield_self { |z| z }.concat([:k])
p n
o = [1.5]
case ARGV.size
when 0 then o
else [2.5]
end << :k
p o
q = [1]
-> (z) { z }.call(q).unshift(:k)
p q
r = [1]
lambda { |z| z }.(r)[1] = 2.5
p r
s = [1.5]
s.tap { |t| t << 2.5 } << :k
p s
t = [1.5]
t.tap { } << nil
p t
