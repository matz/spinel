# A top-level def's UnboundMethod bound to main: bind takes self there.
def five = 5
def who = to_s
def add(a, b = 2, *r, k: 0, &blk) = [a, b, r, k, blk ? blk.call : nil]
def fact(n) = n < 2 ? 1 : n * fact(n - 1)

m = method(:five).unbind.bind(self)
p m.call
p m.receiver.to_s, m.name, m.arity, m.owner
p m == method(:five)

u = method(:who).unbind
w = u.bind(self)
p w.call
p w.unbind.class

a = method(:add).unbind.bind(self)
p a.call(1)
p a.call(1, 3, 4, k: 5) { 6 }
p [1, 2].map(&method(:fact).unbind.bind(self))

def rebind(name) = method(:fact).unbind.bind(self).call(name)
p rebind(5)

kept = [u.bind(self)]
GC.start
p kept[0].call
begin
  m.call(1)
rescue ArgumentError => e
  p e.message
end
