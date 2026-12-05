# A method's own block forwarded to Hash#min or Hash#max: the comparator
# takes two entries, each a [key, value] pair, as a literal block's does.
def lo(h, &b) = h.min(&b)
def hi(h, &b) = h.max(&b)
h = { a: 3, b: 1, c: 2 }
p lo(h) { |x, y| x[1] <=> y[1] }
p hi(h) { |x, y| x[1] <=> y[1] }
p lo(h) { |(_, v1), (_, v2)| v2 <=> v1 }
p lo(h), hi(h)
p h.method(:min).call { |x, y| x[1] <=> y[1] }
p h.method(:max).call { |x, y| x[1] <=> y[1] }
p lo({}) { |x, y| x <=> y }
