# A store made through a Method of a builtin's mutator widens the receiver
# as the same call written out does: the value is neither refused nor lost.
t = [1, 2]
t.method(:push).call("s")
p t

m = [1, 2].method(:<<)
m.call(2.5)
p m.receiver

c = [1, 2]
c.method(:fill).call { |i| i * 0.5 }
p c

# a lambda's parameter, and a block's
out = []
stream = ->(s) { s.method(:<<).call("!") }
stream.call(out)
p out

def visit(n)
  rows = [[[0]], [[1]], [[2]]].fetch(n) if n < 3
  rows.each { |row| row.method(:<<).call(:visited) }
  p rows
end
visit(2)

# a store that fits keeps the Array as it is
ints = [1, 2]
ints.method(:push).call(3)
p ints
