# An op-write through a writer (o.x |= v) marks the ivar assigned, so
# defined?(@x) follows it, and on a boxed attribute it is the operator of
# what the slot holds: a boolean's or nil's own, not an Integer's.
class A
  attr_accessor :w, :f, :g
  def d(n) = [defined?(@w), defined?(@f), defined?(@g)][n]
  def clr = (@w = nil; @f = nil; @g = nil)
  def own = (self.w |= 8)
  def prime = (@w = 1; @f = false; @g = 3)
  def unset = remove_instance_variable(:@w)
end
class B
  attr_accessor :w
  def d(n) = defined?(@w)
  def clr = @w = nil
  def prime = @w = 2
  def initialize = (@w = 1 if ARGV.size > 3)
end
a = A.new
p a.d(0), a.d(1), a.d(2)
a.prime
a.unset
p a.d(0)
a.w = 1 if ARGV.size == 0
p a.d(0)
a.unset
p a.d(0)
x = A.new
x.f = true if ARGV.size == 0
x.f |= false
x.f &= true
p x.d(1), x.f
y = A.new
p y.d(2)
y.g = 6 if ARGV.size == 0
y.g ^= 5
y.g <<= 1
p y.d(2), y.g
objs = [A.new, B.new]
o = objs[ARGV.size + 1]
p o.d(0)
o.w = 3 if ARGV.size == 0
o.w |= 4
p o.d(0), o.w
z = A.new
z.w = 1 if ARGV.size == 0
z.own
p z.d(0), z.w
n = A.new
p n.d(0)
n.clr
p n.d(0), n.d(1), n.d(2)
p A.new.d(0), B.new.d(0)
p A.new.instance_variables, n.instance_variables.sort
y = A.new; y.f = nil
y.f = true
b = y.f ^ true
p b
y.f = y.f ^ true
p y.f
y.f = true
y.f ^= true
p y.f
t = true
t ^= true
p t
y.f = true
y.f |= false
p y.f
y.f &= false
p y.f
y.f ||= true
p y.f
k = A.new
k.f |= true
p k.f, k.d(1)
k2 = A.new
k2.f = nil
k2.f ^= false
k2.f &= true
p k2.f
j = A.new
j.f = ARGV.size == 0 ? 6 : true
j.f &= 3
j.f |= 8
p j.f
class F
  attr_accessor :b
  def d = defined?(@b)
end
fo = F.new
p fo.d
fo.b |= true
p fo.d, fo.b
fo.b &= false
p fo.b
ob = [F.new, A.new][ARGV.size]
p ob.d
ob.b ^= true
p ob.d, ob.b
