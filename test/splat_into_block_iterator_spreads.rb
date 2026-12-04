# A splat argument to an iterator that takes an argument and a block
# spreads into the arguments: find's ifnone, each_with_object's memo,
# cycle's count, upto's and downto's limit, step's limit and stride.
a = [-> { :none }]
p [1, 2].find(*a) { |v| v > 5 }
e = []
p [1, 2].find(*e) { |v| v > 5 }
p [1, 2].detect(*a) { |v| v > 5 }
p({1 => 2}.find(*a) { |k, v| v > 5 })
p((1..2).find(*a) { |v| v > 5 })
def f(*a) = [1, 2].find(*a) { |v| v > 5 }
p f(-> { :none })
def g(t, *a, &b) = t.find(*a, &b)
p g([1, 2], -> { :none }) { |v| v > 5 }
def h(t, *a, &b) = [t, 1][0].detect(*a, &b)
p h({1 => 2}) { |k, v| v > 9 }
w = [[]]
p [1, 2].each_with_object(*w) { |v, o| o << v }
c = [2]
p [1, 2].cycle(*c) { |v| print v }
u = [3]
1.upto(*u) { |v| print v }
puts
d = [1]
3.downto(*d) { |v| print v }
puts
s = [5, 2]
1.step(*s) { |v| print v }
puts
r = ARGV.size > 9 ? [] : [-> { :late }]
p [1, 2].find(*r) { |v| v > 5 }
m = ARGV.size > 9 ? [] : [[0]]
p [1, 2].each_with_object(*m) { |v, o| o << v }
