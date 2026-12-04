# A proc made where it is called answers its argument itself: the local it
# is assigned names the caller's Array, so a store of another kind through
# it reaches that Array too, not a copy.
a = [1, 2]
x = proc { |e| e }.call(a)
x << :k
p a
p x
p x.equal?(a)

b = [1, 2]
y = lambda { |e| e }.(b)
y << "s"
p b

c = [1.5]
z = proc { |n, e| n > 0 ? e : c }.call(1, c)
z << 3
p c

d = [1, 2]
w = proc { |e| e }[d]
w[3] = :z
p d
p w.equal?(d)

h = { a: 1 }
g = proc { |e| e }.call(h)
g["s"] = 2.5
p h
