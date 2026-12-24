# A curried Proc called with a splat takes each of its items as an argument
def two(a, b) = [a, b]
c = method(:two).curry
a = [1, 2]
p c.(*a)
p c.call(*a)
g = ->(x, y, z) { [x, y, z] }.curry
p g.(*a).(3), g[*a][3], g.(*[1, 2, 3]), g.(0, *a)
def three(a, b, c) = [a, b, c]
c = method(:three).curry
a = [1, 2]
s = c.(*a)
p s.class, s.(3), s[*[9]]
p c.(*a, 3), c.(0, *a), c[*a, *["x"]], c.call(*[]).call(*a).call(4)
add = ->(x, y) { x + y }.curry
one = [1]
p add.(*one).(2) + 10, add[*one][5]
def app(f, xs) = f.(*xs)
p app(add, [3, 4]), app(add, [3]).(9)
begin; add.(*[1, 2, 3].map { |z| z }); rescue ArgumentError => e; p e.message; end
v = ->(*xs) { xs.sum }.curry(3)
p v.(*a).(7), v.(*[1, 2, 3, 4].select { |z| z < 4 })
k = {q: [5, 6]}
p add.(*k[:q]), add.(*nil).class
i = 0
p add.(*(i += 1; [i, i]), ).to_s, i
b = ->(x, y, &bl) { bl.(x, y) }.curry
p b.(*a) { |m, n| m * 100 + n }

# many at once, the first application kept
v = (1..20_000).to_a
f = ->(*xs) { xs.size }.curry(1)
p f.call(*v)
g = ->(*xs) { xs.sum }.curry(40_000)
h = g.(*v)
p h.class, h.(*v), h.(*v.map { |x| -x })
p g.(*v, 1).(*v[0, 19_999])
