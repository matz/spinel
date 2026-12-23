# An element read inside a literal's elements is what it reads: the rows a
# block parameter of an iteration over it stores into are c's own
c = [[1, 2], [3, 4]]
{ k: [c, 0][0], j: nil }[:k].each { |r| r[0] = :k }
p c
d = [[5], [6]]
[[d, 1][0], 2][0].each { |r| r << "s" }
p d
h = { a: [1] }
[{ x: h[:a] }][0][:x] << 2.5
p h
