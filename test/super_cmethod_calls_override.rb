# A class method's super runs the method behind it with self still the class
# called: a class method that one calls is the subclass's where the subclass
# overrides it. It ran the parent's, without an error.
class Base
  def self.tag = "base"
  def self.create = "m1 #{tag} #{new.class}"
end
class Mid < Base
  def self.create = "B " + super
end
class Sub < Mid
  def self.tag = "sub"
end
class Leaf < Sub
  def self.tag = "leaf"
  def self.create = "L " + super
end
puts Base.create, Mid.create, Sub.create, Leaf.create

module M1
  def create = "m1 #{tag} #{new.class}"
end
module M2
  def create = "m2 " + super
end
class XBase
  extend M1
  def self.tag = "base"
  def self.create = "B " + super
end
class XSub < XBase
  extend M2
  def self.tag = "sub"
  def self.create = "S " + super
end
class XLeaf < XSub
  def self.tag = "leaf"
end
puts XBase.create, XSub.create, XLeaf.create

module Z1
  def create = "m1 #{self}"
end
class YBase
  extend Z1
  def self.set(v) = @x = v
  def self.create = "base #{@x} " + super
end
class YSub < YBase
end
class YLeaf < YSub
  def self.create = "leaf " + super
end
class Top
  def self.a = "top #{self}"
end
class YMid < Top
  def self.a = "mid #{hook} " + super
  def self.hook = "mh"
end
class Low < YMid
  def self.a = "low " + super
end
class Lowest < Low
  def self.hook = "lh"
end
class Leafy < Lowest
  def self.a = "leafy " + super
  def self.hook = "yh"
end
YBase.set(1); YSub.set(2); YLeaf.set(3)
puts YBase.create, YSub.create, YLeaf.create
puts YMid.a, Low.a, Lowest.a, Leafy.a
class N
  attr_reader :v
  def initialize(v) = @v = v
  def self.new(v) = super(pre(v))
  def self.pre(v) = v + 1
end
class N2 < N
  def self.new(v) = super(v * 10)
  def self.pre(v) = v + 2
  def two = "two"
end
class N3 < N2
  def self.pre(v) = v + 3
  def three = "three #{v}"
end
puts N.new(1).v, N2.new(1).v, N2.new(1).two, N3.new(1).three
[YMid, Lowest, Leafy].each { |k| puts k.a }
[N, N2, N3].each { |k| puts k.new(5).v }
