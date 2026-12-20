# A blockless Array#each or #reverse_each Enumerator, and the ones made the
# same way (map, each_with_index, each_slice, ...), read the Array when they
# are stepped, walked or sized, not when they are made, as CRuby's do.
a = [1, 2, 3]
e = a.each
p e.next
a[1] = 20
a.push(4)
p e.next, e.next, e.next
p((e.next rescue $!.result.equal?(a)))

b = [1, 2, 3, 4, 5]
f = b.reverse_each
p f.next
b.pop(3)
p f.next, f.next
p((f.next rescue $!.class))

c = [1, 2]
g = c.each
p g.peek
c[0] = 9
p g.next, g.next

d = [1, 2, 3]
m = d.map
w = d.each_with_index
s = d.each_slice(2)
k = d.each_cons(2)
i = d.each.with_index(1)
d << 4
p m.size, m.to_a, m.with_index { |x, j| x * j }
p w.size, w.to_a
p s.size, s.to_a
p k.size, k.to_a
p i.to_a

# #rewind steps the Array as it is then, and #size counts it now
n = [1, 2, 3]
r = n.each
p r.next
n.shift
r.rewind
p r.next, r.size
n.clear
p r.size
o = []
q = o.each_slice(2)
o.push(1, 2, 3)
p q.size, q.to_a

# a receiver whose type is not known when it is compiled reads it too
x = [1, 2]
x = :s if ARGV.size > 99
xe = x.each
xr = x.reverse_each
xs = x.each_slice(2)
x << 3
p xe.to_a, xr.to_a, xe.size, xs.to_a
