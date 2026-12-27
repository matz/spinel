# An index read out of a Hash that a program method hands back (it answers
# its parameter) may be a Range, and selects a span.
def id(v) = v
def y(v) = yield(v)
h = { k: 1..2, j: 0 }
p [10, 20, 30][id((nil; h))[y(:k) { |v| v }]]
p [10, 20, 30][id({ k: 0..1, j: 2 })[:k]]
p [10, 20, 30][id([1, 1..2])[1]]
