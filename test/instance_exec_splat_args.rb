# instance_exec given a splat: each of the Array's elements is an argument,
# on a builtin's value and on an object, to named and numbered parameters.
class Q; def initialize = @v = 7; end
def y(*r) = yield(*r)
p y(1) { it }, y(1) { _1 }, y([1, 2]) { _1 }, y([1, 2]) { [_1, _2] }
p Q.new.instance_exec(1) { it }
p Q.new.instance_exec(*[1]) { it }
ar = [1]
p Q.new.instance_exec(*ar) { it }
p Q.new.instance_exec(*ar) { _1 }
p Q.new.instance_exec(*ar) { [_1, _2] }
p Q.new.instance_exec(*ar) { |x| x }
p Q.new.instance_exec(*ar) { [@v, it] }
ab = [[1, 2]]
p Q.new.instance_exec(*ab) { [_1, _2] }, Q.new.instance_exec([3, 4]) { [_1, _2] }, Q.new.instance_exec([3, 4]) { _1 }, Q.new.instance_exec([3, 4]) { it }
p Q.new.instance_exec(5) { [_1, _2] }, Q.new.instance_exec(5, 6, 7) { [_1, _2] }, Q.new.instance_exec { _1 }
p Q.new.instance_exec("a", *ar) { [_2, _1, @v] }
def sv(o, *args) = o.instance_exec(*args) { |x| [self, x] }
p sv("s", 1), sv("s", 1, 2), sv("s", [3, 4]), sv("s")
a = [1]
br = [a]
a.instance_exec(*br) { |x| x << 2 }
p a
p 5.instance_exec(*[[1, 2]]) { |x, y| [self + x, y] }
def su(*args) = [9].instance_exec(*args) { |x, *r| [first, x, r] }
p su(1, 2, 3), su, su([1, 2])
def hv(*args) = { k: 1 }.instance_exec(0, *args) { |x, y = 5| [self[:k], x, y] }
p hv(1), hv
def cw(*args) = "abc".instance_exec(*args) { |x| upcase + x.to_s }
p cw(1), cw(nil)
def it1(*args) = "s".instance_exec(*args) { it }
p it1(1), it1([1, 2])
def t(*args) = Q.new.instance_exec(*args) { |x| [@v, x] }
p t(1), t(1, 2), t([3, 4]), t
def u(*args) = Q.new.instance_exec(*args) { |x, y| [@v, x, y] }
p u(1), u(1, 2), u([3, 4]), u
def v(*args) = Q.new.instance_exec(0, *args) { |x| [@v, x] }
p v(1), v
def w(*args, &b) = Q.new.instance_exec(*args, &b)
p w(1) { |x| [@v, x] }, w([5]) { |x| x }
def z(*args) = Q.new.instance_exec(*args) { |x = 9| [@v, x] }
p z, z(1), z([1, 2])
def s(*args) = Q.new.instance_exec(*args) { |*x| [@v, x] }
p s, s(1), s([1, 2])
def i(*args) = Q.new.instance_exec(*args) { it }
p i(1), i([1, 2])
def n(*args) = Q.new.instance_exec(*args) { _1 }
p n(1), n([1, 2])
def l(*args) = Q.new.instance_exec(*args) { |x,| x }
p l(1), l([1, 2])
