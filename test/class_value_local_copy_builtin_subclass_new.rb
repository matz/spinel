# A class value copied to a second local (`i = k`) names the class k holds:
# new on an anonymous or named subclass of a builtin through the copy
k = Class.new(Array) { }
i = k
p i.new(2, 0)
p i.new([1])
r = Class.new(Range) { }
q = r
p q.new(1, 2)
h = Class.new(Hash) { }
g = h
x = g.new(5)
p x[:a]
class MyA < Array; end
m = MyA
n = m
p n.new(2, 7), n.new(2, 7).class
