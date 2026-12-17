identity = ->(x) { x }
p ->(a = identity.call(9), b) { [a, b] }.call(4)

f = proc { |a = identity.call(9), *rest, b, c| [a, rest, b, c] }
p f.call(4)
p f.call(4, 5)
p f.call(1, 2, 3, 4)
p f.call([1, 2, 3, 4])

g = ->(x, y = identity.call(9), z) { -> { [x, y, z] } }
p g.call(2, "kept").call
