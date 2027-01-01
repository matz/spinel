# A singleton def after `obj.extend(M)` that calls super reaches the module's
# method, in every way of writing it.
module Base
  def x = 11
  def y = 2
end
class Holder; end

a = Holder.new
a.extend(Base)
def a.x = super + 1
def a.y = super * 5
p a.x, a.y

b = Holder.new
b.extend(Base)
b.define_singleton_method(:x) { super() + 2 }
p b.x

c = Holder.new
c.extend(Base)
p c.x
class << c
  def x = super + 3
  def y = 40
end
p c.x, c.y

d = Holder.new
d.extend(Base)
2.times { def d.x = super + 4 }
p d.x

3.times do
  e = Holder.new
  e.extend(Base)
  def e.x = super + 5
  p e.x
end
p [a, Holder.new].map { |q| q.respond_to?(:x) ? q.x : 0 }

# The object's own defs stand together above the module: one that calls super
# shares their link, and replaces them there.
f = Holder.new
f.extend(Base)
def f.y = 100
class << f
  def x = super + 3
  def y = super + 1
end
p f.y, f.x

g = Holder.new
g.extend(Base)
def g.x = 22
def g.y = super * 5
def g.x = super + 100
p g.x, g.y

# a def written again, after another of the object's own also called super
h = Holder.new
h.extend(Base)
def h.x = super + 1
def h.y = super + 2
def h.x = super + 200
p h.x, h.y
