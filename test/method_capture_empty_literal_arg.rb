# An empty Array or Hash literal handed to a Method of a builtin that other
# calls hand a String keeps its own class: the wrapper takes any value.
a = [1, 2].method(:push)
p a.call([])
p a.call(String.new("t"))
h = [0].method(:push)
p h.call({})
p h.call(:s)
m = [[1]].method(:push)
p m.call([])
c = [1, 2].method(:concat)
p c.call([])
p c.call([3])
