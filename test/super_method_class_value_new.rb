# super_method of a class method's Method taken on a class held in a value:
# the parent's bare `new` builds the class the Method was taken on.
def id(v) = v
class Base
  def self.make(value) = new(value)
  def self.build(v) = make2(v)
  def self.make2(v) = new(v)
  def initialize(v) = (@label = v)
  def label = @label
end
class Child < Base
  def self.make(value) = :override
  def self.build(v) = :own_build
  def initialize(value) = (@label = "child")
end
class Other < Base
  def self.make(value) = :other
  def self.build(v) = :own_build
end
m = id(Child).method(:make).super_method
p m
o = m.call("captured")
p [o.class, o.label]
o = id(Child).method(:build).super_method.call("x")
p [o.class, o.label]
o = id(Other).method(:build).super_method.call("x")
p [o.class, o.label]
p id(Base).method(:make).super_method
ks = [Child, Other]
p ks.map { |k| k.method(:make).super_method.call("z").class }
p ks.map { |k| k.method(:make).super_method.to_proc.call("z").label }
p Child.make(1), Base.make("b").label
