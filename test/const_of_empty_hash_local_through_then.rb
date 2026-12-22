# A constant written from a local whose writes are an empty Hash and the
# local passed back through a call that answers its receiver (then with
# an identity block, tap, itself): the constant holds the Hash.
h = {}
h = h.then { |v| v }
C = h
p C
g = {}
g = g.tap { |v| v.size }
D = g
p D
k = Hash.new(0)
k = k.itself
E = k
p E, E[:x]
m = {}
m = m.then { |v| v }
m[:a] = 1
F = m
p F
