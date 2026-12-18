# dup and clone of a Random held in a value that may hold a String copy the
# generator: the copy continues from the same state, apart from the original.
r = Random.new(5)
x = r
x = "s" if ARGV.size > 99
w = x.dup
p r.rand(100) == w.rand(100)
r.rand(100)
v = x.clone
p r.rand(1000) == v.rand(1000)
p w.equal?(r), v.equal?(r)
p w.class
f = Random.new(7).freeze
y = f
y = "s" if ARGV.size > 99
p y.clone.frozen?, y.dup.frozen?
