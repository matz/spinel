# Method#receiver of a Method taken on an Array, Hash or String literal is the
# object the Method was bound to, which its calls changed: it read a fresh
# copy of the literal (an Array), or was refused (a Hash)
m = [0].method(:push)
m.call(1)
p m.receiver, m.receiver.equal?(m.receiver)
"xy".each_byte(&m)
p m.receiver
h = { a: 1 }.method(:store)
h.call(:b, 2)
p h.receiver, h.receiver.equal?(h.receiver)
t = "ab".method(:upcase)
p t.receiver, t.call
u = :sym.method(:to_s)
p u.receiver
n = 5.method(:+)
p n.receiver, n.call(1)
