class Base
  attr_reader :n
  attr_accessor :w, :z
  def initialize(n) = (@n = n; @w = "w"; @z = nil)
end
class Bag < Base
  attr_writer :n
end
def z(v) = [v.n, v.w, v.z]
o = Bag.new(5)
p z(o), o.n, o.w
def o.n = 77
p z(o), o.n, o.w
def o.w = 3
def o.w=(v)
  @w = v * 2
end
p z(o)
o.w = 4
p o.instance_variable_get(:@w)
def o.z = super.inspect
p z(o), z(o.dup), z(Bag.new(1))
p Bag.instance_methods(false).sort, Base.instance_methods(false).sort, o.methods.include?(:w)
q = Bag.new(8)
q.w = "k"
p q.w
def q.zork = 1
q.w = "m"
p q.w, q.n
def q.w=(v)
  @w = [v]
end
q.w = 5
p q.w
