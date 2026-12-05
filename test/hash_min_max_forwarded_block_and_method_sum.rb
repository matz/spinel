# A method's `&b` forwarded to Hash#min and Hash#max compares two
# [key, value] pairs, as a literal block does; and Hash#sum is a
# Method a program can capture and call with a block.
def least(h, &b) = h.min(&b)
def most(h, &b) = h.max(&b)

h = { a: 3, b: 1, c: 2 }
p least(h) { |x, y| x[1] <=> y[1] }
p most(h) { |x, y| x[1] <=> y[1] }
p least(h) { |x, y| y[0] <=> x[0] }
by_value = ->(x, y) { x[1] <=> y[1] }
p least(h, &by_value)
p most(h, &by_value)

m = h.method(:sum)
p m.arity
p m.call { |k, v| v }
p m.call([]) { |k, v| [k] }
p h.method(:sum).call(10) { |_, v| v * 2 }
