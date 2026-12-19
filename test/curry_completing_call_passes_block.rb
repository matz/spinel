# The call that completes a curried Proc's arguments hands its block to
# the base Proc, whether the curry's arity is known where it is called or
# only at run time.
a = lambda { |x, y, &b| b }
p(a.curry[1].call(2) {} == nil)
p a.curry.call(1).call(2) { 9 }.call
p(a.curry[1][2] == nil)
p a.curry.(1).(2) { 3 }.class

add = lambda { |x, y, &b| b ? b.call(x + y) : x + y }
pr = proc { |v| v * 10 }
p add.curry[1][2]
p add.curry[1].(2, &pr)
p add.curry.(1, 2) { |v| -v }
m = proc { |x, y, &b| [x, y, b&.call] }
p m.curry[1].call(2) { :blk }
c3 = lambda { |a, b, c, &k| k.call(a + b + c) }.curry
p c3[1][2].call(3) { |s| s * 2 }

def via(c) = c.call(2) { 5 }
p via(a.curry[1]).call
k = lambda { |&b| b }
p k.curry.call { 6 }.call
p k.curry[] { 7 }.call
h = [a.curry[1]]
p h[0].(2) { 8 }.call
