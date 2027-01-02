# a lambda's parameter assigned a value of another type than the calls pass
->(x, y) { x = y; p x }.call(1.5, 1)
->(x, y) { p x; x = y; p x }.call(1, 2.5)

swap = ->(x, y) { x, y = y, x; p x, y }
swap.call(1.5, 1)

maybe = ->(x, y) { x = y if y; p x }
maybe.call(1.5, nil)
maybe.call(1.5, 2)

tail = ->(x, y) { x = y; x }
p tail.call(1.5, 1), tail.call(0.5, 3) / 2, tail.curry[2.5][4]
p tail.parameters, tail.arity

text = lambda { |x, n = 2| x = x.to_s * n; x }
p text.call(1), text.(2.5, 1)

held = ->(x, y) { x = y; f = -> { x }; x = [x]; f }
p held.call(1.5, 1).call

# a default that assigns an earlier parameter runs before the body
->(x, y = (x = 2)) { p x; x = 3; p x, y }.call(1)
->(x, y: (x = 2)) { p x; x = 3; p x, y }.call(1)
->(x, y = (x = "s")) { p x; x = 2.5; p x, y }.call(1)
->(x, y = (x = nil)) { p x; x = 3; p x, y }.call(1)
->(x, y = [1].each { |v| x = v + 8 }) { p x; x = 3; p x, y }.call(1)
->(x = 1, y = ((x, q = 7, 8); q)) { p x; x = 3; p x, y }.call
->(x, y = (x = 2), z = x) { p x; x = 3; p x, y, z }.call(1)
->(x, y = (x = 2)) { p x; x = 3; p x, y }.call(1, 5)
