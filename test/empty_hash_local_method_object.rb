# Method objects of a local that only ever holds an empty Hash literal
# (no store types it): the Hash's own methods, as a typed Hash's are.
h = {}
h = (h)
p h.method(:key?) == h.method(:value?)
p h.method(:key?) == h.method(:key?)
p h.method(:key?).call(1)
p h.method(:size).call
g = {}
p g.method(:empty?).call
p g.method(:fetch).call(:x, 7)
m = g.method(:key?)
p m.arity
p m.owner
