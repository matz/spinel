# A store into an element a Method of a builtin answers, or into what its
# iterator hands the block, widens the receiver's rows as a direct call's does.
x = [[1], [2]]
x.method(:[]).call(0) << "q"
p x
y = [[1, 2], [3]]
m = y.method(:[])
m.call(1) << 2.5
m[0] << :s
p y
z = [[1], [2]]
z.method(:first).call << "f"
z.method(:last).() << nil
p z
w = [[1], [2]]
w.method(:at).call(1).push(1.5)
p w
h = { a: [1] }
h.method(:[]).call(:a) << "h"
p h
t = [[1, 2], [3, 4]]
t.method(:each).call { |r| r.concat([1.5]) }
p t
u = [[1], [2]]
m = u.method(:each)
m.call { |r| r << "s" }
p u
v = [[1], [2]]
v.method(:map).call { |r| r.push(:x) }
p v
w = [[1], [2]]
w.method(:each_with_index).call { |r, i| r << i * 0.5 }
p w
h = { a: [1], b: [2] }
h.method(:each_value).call { |r| r << "v" }
p h
s = [[1], [2]]
s.method(:select).call { |r| r << nil; true }
p s
