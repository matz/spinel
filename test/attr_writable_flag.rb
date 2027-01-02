# attr's old flag: attr :x, true makes a writer too, attr :x, false does not
class A
  attr :x, true
  attr "y", true
  attr :z, false
  attr :a, :b
  def initialize = (@x = 1; @y = 2; @z = 3; @h = 4)
  def hide = (self.h += 1; h)
  private
  attr :h, true
end
a = A.new
a.x = 5
a.y += 4
p a.x, a.y, a.z, a.hide
p a.respond_to?(:x=), a.respond_to?(:z=), a.respond_to?(:h=)
p A.instance_methods(false).sort, A.private_method_defined?(:h=)

module M
  attr :m, true
end
class B
  include M
  class << self
    attr :cfg, true
  end
end
b = B.new
b.m = 3
B.cfg = 5
p b.m, B.cfg

c = Class.new do
  attr :v, true
end
o = c.new
o.v = 7
p o.v
B.class_eval do
  attr :late, true
end
b.late = 9
p b.late

# in a block with a self of its own, attr is that object's
class Builder
  def method_missing(n, *a) = puts("#{n} #{a.inspect}")
  def respond_to_missing?(*) = true
  def build(&b) = instance_eval(&b)
end
Builder.new.build { attr :x, true }
