# `send(:initialize)` on a local that holds a fresh Hash or Array where the
# call runs, though a later write makes the local hold other values (a
# boxed local): the builtin's initialize runs again on the object.
h = { foo: "x", bar: "y" }
h.send(:initialize) { |_, k| k.to_s * 2 }
p h[:a], h.size
h = [h].first
p h[:b]

g = { a: 1 }
g.send(:initialize, 5)
p g[:z], g
g = [g, 1].first
p g[:q]

a = [1, 2]
a.send(:initialize, 3) { |i| i * 2 }
p a
a = [a].first
p a.size
