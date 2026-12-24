# unbind of a Method no name traces (read out of a Hash, a parameter, an Array),
# and of its super_method: bind_call runs the method it holds.
if ARGV.empty?
  class Parent
  end
end
class Child < Parent
  def self.read = :child
end
top = Child.method(:read)
class Parent
  def self.read(x, k:) = [self, x + k]
end
top = { k: top }.fetch(:k)
p top.super_method.unbind.bind_call(Child, 3, k: 4)

class P
  def m(x) = [:p, x]
  def a(x) = [:p, block_given? ? yield(x) : :none]
  def self.s(x) = [self, block_given? ? yield(x) : :none]
end
class C < P
  def m(x) = [:c, x]
  def a = :child
  def self.s = :child
end
o = C.new
m = [o.method(:m), 1][0]
p m.unbind.bind_call(o, 3)
p m.super_method.unbind.bind_call(o, 3)
u = { k: o.method(:a) }.fetch(:k).super_method.unbind
p u.bind_call(o, 4) { |x| x * 2 }
p u.bind_call(P.new, 4)
def id(m) = m
p id(P.method(:s)).unbind.bind_call(C, 3)
v = { k: C.method(:s) }.fetch(:k).super_method.unbind
p v.bind_call(C, 4) { |x| x * 2 }
p v.bind_call(P, 4)

# the same for a class method, told by its own class
class Meta
  def self.f(x) = [self, x]
  class << self
    alias g f
  end
end
class Submeta < Meta
  class << self
    alias h f
  end
end
[Meta.method(:f), Meta.method(:g), Submeta.method(:h), Submeta.method(:f)].each { |m|
  u = m.unbind
  begin; p u.bind_call(Submeta, 1); rescue TypeError => e; p e.message; end
  begin; p u.bind_call(Meta, 1); rescue TypeError => e; p e.message; end
}

class Q; def self.w(x, k: 1) = [self, x, k]; end
class R < Q; end
p Q.method(:w).then { |m| m.unbind }.bind_call(R, 1)
p [Q.method(:w)].map(&:unbind).first.bind_call(R, 1)
