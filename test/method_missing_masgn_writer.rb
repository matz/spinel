# A writer target of a multiple assignment whose receiver has no such
# writer calls the receiver's method_missing with the writer's name, for a
# typed receiver and for a boxed one beside a class with the writer.
class Q
  def method_missing(n, *a) = (puts "Q #{n} #{a.inspect}"; :ignored)
  def respond_to_missing?(*) = true
end
class R
  def method_missing(name, value) = (puts "R #{name} #{value.inspect}")
end
class W; attr_accessor :x, :y; end

q = [Q.new, Q.new]
q[0].a, q[1].b = 7, 8
g = Q.new
g.f, g.h = 1, 2
g.y, g.z = 5
p((g.c, g.d = 3, 4))

def r(o, n) = (puts "recv #{n}"; o)
def v(n) = (puts "val #{n}"; n)
r(g, 1).m, r(g, 2).n = v(9), v(10)

[Q.new, R.new, W.new].each do |o|
  o.x, o.y = 1, 2
  o.x, o.y = 3
  p [o.x, o.y] if o.is_a?(W)
end

# a boxed receiver whose classes all miss the writer
[Q.new, R.new].each { |o| o.k, tail = 5, 6; p tail }
# a method_missing that changes the source Array runs after its element is taken
$values = [1, 2]
class S; def method_missing(n, *a) = ($values[1] = 99); end
s = S.new
s.x, tail = $values
p tail
# a short Integer Array passes nil
t = [1, 2, 3].select { |x| x < 2 }
g.u, g.v = t
arr = [1]
g.a, g.b = arr
g.a, g.b, g.c = *[1, 2]
ints = [10, 20]
g.a, g.b, g.c = ints
# a boxed receiver of program classes alone, none with the writer
def pick(i) = i.even? ? Q.new : R.new
2.times { |i| o = pick(i); o.k, tail = 5, 6; p tail }
o3 = rand < 2 ? Q.new : R.new
o3.k, o3.j = :a, :b
# a receiver typed as a class whose subclass has the writer, from an Array
class A0; def method_missing(n, *a) = (puts "A0 #{n} #{a.inspect}"); end
class B0 < A0; def k=(v); puts "B0 k= #{v}"; end; end
vals = [1, 2]
a0 = A0.new
a0.k, tail = vals
p tail
b0 = B0.new
b0.k, tail = vals
# a method_missing that returns nil: the store drops the value
class N0; def method_missing(n, *a) = (a.first > 0 ? a.first : nil); end
n0 = N0.new
n0.x, tail = -1, 2
p tail
# self of a method a subclass with the writer inherits: each object's class decides
class A1
  def method_missing(n, *a) = (puts "A1 #{n} #{a.inspect}")
  def set = (self.k, t = 1, 2; t)
end
class B1 < A1; def k=(v); puts "B1 k= #{v}"; end; end
class C1 < A1; end
p A1.new.set
p B1.new.set
p C1.new.set
# a field named like the writer does not change what method_missing receives
class X1
  def initialize; @x = 5; end
  def method_missing(n, *a) = (p [n, a])
end
x1 = X1.new
x1.y, x1.x = [1, 2, 3].select { |v| v < 2 }
