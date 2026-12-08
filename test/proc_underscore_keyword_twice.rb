# An underscore keyword may stand twice in a parameter list (`_:, _: 2`):
# the lambda compiles, with one binding for the key, and reports both.
l = -> _, _, _ = 1, *_, _:, _: 2, **_, &_ {}
p l.parameters
k = ->(a, _:, _: 2) { a }
p k.parameters
p k.arity
