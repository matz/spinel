# A range is a Float range when EITHER endpoint is one, and its endpoint
# methods answer the endpoint the caller wrote (#3837).
p((-Float::INFINITY..5).max)
p((-Float::INFINITY..5).last)
p((1..5.0).min)
p((1.0..5.0).max)
p((1..5).max)
p((0.5..5).max)
p((1..5.5).min)

# ...and so does a local that holds only such a literal
q = 0.5..3
p q.end, q.last, q.max, q.end + 1
x = 0.5...3
p x.end, x.last
e = 3.5..3
p e.end, e.max
f = -Float::INFINITY..5
p f.end, f.max
r = 0.5..2.5
p r.end, r.max
