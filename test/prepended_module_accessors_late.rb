# A module prepended in a reopened class brings its accessors in front from there on.
module M
  attr_accessor :v
end
class C
  def v = 1
end
c = C.new
p c.v
class C
  prepend M
end
c.v = 3
p c.v
class D < C
  def v = super.to_s + "!"
end
d = D.new
d.v = 7
p d.v
p C.instance_methods(false), M.instance_methods.sort
p C.instance_method(:v).owner
p c.method(:v=).owner
module Loud
  attr_accessor :name
end
class Cat
  prepend Loud
end
class Kitten < Cat
  def name = "kit #{super}"
end
k = Kitten.new
k.name = "tom"
p k.name
module Top
  def name = "top #{super}"
end
class Cat
  prepend Top
end
p k.name
