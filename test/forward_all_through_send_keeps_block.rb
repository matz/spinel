# `...` handed on by a method whose target is a send or a Proc's call: the
# keywords and the block reached it only where a caller wrote them, and a
# caller that passes `...` on itself lost them, the keywords becoming a Hash
# argument.
class Relay
  def initialize = @pr = ->(*a, **k, &b) { [a, k, b&.call] }
  def f(...) = mid(...)
  def mid(...) = public_send(:tgt, ...)
  def tgt(a, b = 9, *r, k: 0, &bl) = [a, b, r, k, bl&.call]
  def pr(...) = pr2(...)
  def pr2(...) = @pr.call(...)
end
r = Relay.new
p r.f(1), r.f(1, 2, 3, k: 4) { 5 }, r.pr(1), r.pr(1, z: 2) { 3 }, r.pr

# the same below a method_missing, whose calls spell another name
class Missing
  def method_missing(n, ...) = am(n, ...)
  def respond_to_missing?(n, p = false) = true
  def am(m, ...) = a2(m, ...)
  def a2(m, ...) = public_send(:"g_#{m}", ...)
  def g_x(a = 0, *r, k: 0, **o, &b) = [a, r, k, o, b&.call(a)]
  def g_y = yield(2)
  def g_z = 7
end
a = Missing.new
p a.x(1, 2, k: 3, q: 4) { |v| v + 1 }, a.y { |v| v * 2 }, a.z, a.x
p a.am(:x, 5) { 6 }, [a, 1][0].x(1, k: 2) { 3 }
h = { k: 9 }
p a.x(**h), a.x(h), a.x(*[1, 2], **h, &:succ)
begin
  a.z(1)
rescue ArgumentError => e
  puts e.message
end

# a method_missing and a method of its own name for the target
class Direct
  def method_missing(n, ...) = am(n, ...)
  def respond_to_missing?(n, p = false) = true
  def am(m, ...) = g(...)
  def g(*a, k: 0, &b) = [a, k, b&.call]
end
p Direct.new.any(1, k: 2) { 3 }, Direct.new.any

# a builtin for the target: keywords become one Hash, and no keywords pass
# nothing, also where another call of the program passes some
class Builtin
  def initialize = (@h = { a: 1 }; @s = "abcab")
  def f(...) = mid(...)
  def mid(...) = send(:puts, ...)
  def d(...) = d2(...)
  def d2(...) = @h.send(:dig, ...)
  def each3(...) = e2(...)
  def e2(...) = [1, 2, 3].public_send(:each_slice, ...)
  def s(...) = s2(...)
  def s2(...) = @s.public_send(:split, ...)
end
b = Builtin.new
b.f(1)
b.f
b.f(2, k: 3)
p b.d(:a)
b.each3(2) { |q| p q }
p b.s, b.s("b")
b.s("b") { |q| p q }
begin
  b.s("b", k: 1)
rescue TypeError => e
  puts e.message
end

# an empty Hash or Array among the arguments, with a block in one of the calls
def list(*a) = a
def l1(...) = l2(...)
def l2(...) = send(:list, ...)
p l1({}) { |x| [x] }
p l1(1, **{})
p l1([], k: 3)
def written(*a, **k, &b) = list(*a, **k, &b)
p written({}) { 1 }
p written(1, **{})
p written([], 2)
def strings(*a, &b) = list(*a, &b)
p strings("s", {}) { 1 }
p strings("t")
