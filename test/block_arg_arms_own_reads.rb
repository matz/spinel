# A block argument with a block written in one arm and a Method in the other:
# each arm the receiver's class picks reads its own copy of the variables
class Integer; def pl(x) = self + x; end
class TrueClass; def pl(x) = [:t, x]; end

def b(n) = n > 1

c = b(2)
x = 5
p [1, 2, 3].map(&(c ? c.method(:pl) : proc { |v| v * 2 }))
p [1, 2, 3].map(&(!c ? c.method(:pl) : proc { |v| v * 2 }))
p [[1, 2], [3]].map { |a| a.map(&(c ? x.method(:pl) : proc { |q| q })) }
[1, 2].each { |i| p [1, 2].map(&(i > 1 ? i.method(:pl) : ->(v) { v * i })) }
