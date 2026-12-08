# An Array method given another instance of an Array subclass, with the
# receiver an instance of one too, answers what Array's own does.
class Stack < Array; end
k = Stack.new([1])
j = Stack.new([3, 1])
x = k + k
p x
p x.class
p k + j
p (k + j).size
p k - j
p j - k
p k & j
p k | j
p k == j
p k == Stack.new([1])
p (k <=> j)
p k.zip(j)
p j.product(k)
p k.concat(j)
p k

class Words < Array; end
w = Words.new(["a", "b"])
v = Words.new(["b", "c"])
p w + v
p w - v
p w | v
p (w + v).map(&:upcase)

class Name < String; end
n = Name.new("ab")
p n + n
p (n + n).class

class Table < Hash; end
t = Table.new
t[1] = 2
u = Table.new
u[3] = 4
p t.merge(u)
p t.merge(u).class
