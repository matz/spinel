# inject on a boxed receiver (a method that may answer a String too): the
# accumulator a block hands a lambda is the seed's kind, not the Integer a
# lambda's untyped parameter defaults to.
def id(v) = v
id("emi") if ARGV.size > 99
f = ->(m, k) { m << k }
p(id([1]).inject([]) { |m, k| f.call(m, k) })
g = ->(m) { m.class }
p(id([1, 2]).inject([]) { |m, k| p g.call(m); m << k })
h = ->(m, k) { m.push(k) }
p(id([3]).reduce([]) { |m, k| h.call(m, k) })
p(id([4]).inject(:a) { |m, k| g.call(m) })
p(id([5, 6]).inject { |m, k| g.call(m) })
