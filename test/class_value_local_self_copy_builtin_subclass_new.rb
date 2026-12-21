# A local holding a subclass of Array that is written from itself (`k = k`)
# or back from a copy (`t = k; k = t`) still names that class: new takes
# Array's arguments.
class A < Array; end
k = A
k = k
p k.new(2, 0)
p k.new([1])
j = A
t = j
j = t
p j.new(2, 0)
c = Class.new(Array) { }
c = c
p c.new(1, 5)
a = A
b = a
a = b
b = a
p b.new(1, 7)
class B < Array; end
m = A
m = B if ARGV.size > 5
m = m
p m.new(1, 3), m
