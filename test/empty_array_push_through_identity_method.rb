# An empty Array pushed into through a method that answers its argument,
# where the method also takes other kinds, takes the push as element
# evidence.
def id(v) = v
id("s") if ARGV.size > 99
a = []
id(a) << "x"
a << 1
p a
b = []
"a1b2".scan(/([a-z])(\d)/) { |m, n| id(b) << m; b << n.to_i }
p b
h = {}
id(h)[:k] = "v"
h[:n] = 2
p h
c = []
id(c).push(1.5, :s)
c << 3
p c
