# `q = pr; m(&q)`: a proc literal handed on as a block through a second local.
# m calls it with boxed arguments, so its parameters hold any value, as they
# do for `m(&pr)`: left on the Integer default they read a String's address.
def run(v) = yield(v)
def two(v) = yield(v, "z")
def held(v, &b) = b.call(v)

up = ->(s) { s.upcase }
q = up
p run("a", &q)
r = q
p held("b", &r)

pair = proc { |a, b| [a, b] }
u = (pair)
p two("k", &u)

# a builtin iterator types them from the elements
inc = ->(x) { x + 1 }
i = inc
p [1, 2].map(&i)
half = ->(x) { x / 2 }
h = half
p [1.0, 3.0].map(&h)
